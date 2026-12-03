#include "UnrealImageCapture.h"
#include "Engine/World.h"
#include "ImageUtils.h"

#include "RenderRequest.h"
#include "common/ClockFactory.hpp"

UnrealImageCapture::UnrealImageCapture(const common_utils::UniqueValueMap<std::string, APIPCamera*>* cameras)
    : cameras_(cameras)
{
    //TODO: explore screenshot option
    //addScreenCaptureHandler(camera->GetWorld());
}

UnrealImageCapture::~UnrealImageCapture()
{
}

// BEIMING patch: 见 CameraAccessMutex() 注释（热换装 vs RPC 取图互斥）
std::mutex& UnrealImageCapture::CameraAccessMutex()
{
    static std::mutex mutex;
    return mutex;
}

void UnrealImageCapture::getImages(const std::vector<msr::airlib::ImageCaptureBase::ImageRequest>& requests,
                                   std::vector<msr::airlib::ImageCaptureBase::ImageResponse>& responses) const
{
    // BEIMING patch: 此处不再全程持锁——getSceneCaptureImage 内部只在"快照+收集"
    // 快速段持锁，并在阻塞等待游戏线程回调（getScreenshot）之前释放。
    // 若在此持锁阻塞，会与热换装（游戏线程持同一把锁刷新相机）互锁死等：
    // RPC 线程等游戏线程回调 → 游戏线程等锁 → 永久卡死
    if (cameras_->valsSize() == 0) {
        for (unsigned int i = 0; i < requests.size(); ++i) {
            responses.push_back(ImageResponse());
            responses[responses.size() - 1].message = "camera is not set";
        }
    }
    else
        getSceneCaptureImage(requests, responses, false);
}

void UnrealImageCapture::getSceneCaptureImage(const std::vector<msr::airlib::ImageCaptureBase::ImageRequest>& requests,
                                              std::vector<msr::airlib::ImageCaptureBase::ImageResponse>& responses, bool use_safe_method) const
{
    std::vector<std::shared_ptr<RenderRequest::RenderParams>> render_params;
    std::vector<std::shared_ptr<RenderRequest::RenderResult>> render_results;

    // BEIMING patch: 持锁段 1——一次性快照相机指针并校验有效性 + 改可见性。
    // 后续 OnEndDraw 延迟回调运行于游戏线程且已释放锁，期间机型热换装/SimMode
    // 重建可能销毁相机并重建 cameras_ 映射——回调不得再查映射表或解引用悬空
    // 指针（曾致 EXCEPTION_ACCESS_VIOLATION 0x2 崩溃：地面站取图撞上 Tab 切机型）
    std::vector<APIPCamera*> camera_snapshot;
    bool visibilityChanged = false;
    {
        std::lock_guard<std::mutex> lock(CameraAccessMutex());
        camera_snapshot.reserve(requests.size());
        for (const auto& request : requests) {
            APIPCamera* camera = nullptr;
            const auto it = cameras_->find(request.camera_name);
            if (it != cameras_->getMap().end()) {
                camera = it->second;
                if (!IsValid(camera)) {
                    camera = nullptr;
                }
            }
            camera_snapshot.push_back(camera);
        }

        for (unsigned int i = 0; i < requests.size(); ++i) {
            APIPCamera* camera = camera_snapshot[i];
            if (camera == nullptr) {
                continue;
            }
            //TODO: may be we should have these methods non-const?
            if (requests[i].image_type == ImageType::Annotation) {
                if (camera->GetAnnotationNameExist(requests[i].annotation_name)){
                    visibilityChanged = const_cast<UnrealImageCapture*>(this)->updateCameraVisibility(camera, requests[i]) || visibilityChanged;
                }
            }
            else {
                visibilityChanged = const_cast<UnrealImageCapture*>(this)->updateCameraVisibility(camera, requests[i]) || visibilityChanged;
            }
        }
    }

    if (use_safe_method && visibilityChanged) {
        // We don't do game/render thread synchronization for safe method.
        // We just blindly sleep for 200ms (the old way)
        std::this_thread::sleep_for(std::chrono::duration<double>(0.2));
    }

    UGameViewportClient* gameViewport = nullptr;
    // BEIMING patch: 持锁段 2——收集渲染参数（解引用快照相机拿 capture/RT）。
    // 此段结束即释放锁，getScreenshot 阻塞等待游戏线程回调期间不得持锁
    {
        std::lock_guard<std::mutex> lock(CameraAccessMutex());
    for (unsigned int i = 0; i < requests.size(); ++i) {

        APIPCamera* camera = camera_snapshot[i];

        responses.push_back(ImageResponse());
        ImageResponse& response = responses.at(i);
        if (camera == nullptr) {
            // BEIMING patch: 相机已被热换装/重建销毁——本帧该请求回占位错误，
            // 不再解引用（旧代码此处直接解引用悬空指针）
            response.message = "Camera is not available (airframe swapping or camera removed)";
            continue;
        }

        if (gameViewport == nullptr) {
            gameViewport = camera->GetWorld()->GetGameViewport();
        }

        UTextureRenderTarget2D* textureTarget = nullptr;
        USceneCaptureComponent2D* capture = nullptr;
        if (requests[i].image_type == ImageType::Annotation) {
            if (camera->GetAnnotationNameExist(requests[i].annotation_name)) {
                capture = camera->getCaptureComponent(requests[i].image_type, false, requests[i].annotation_name);
                if (capture == nullptr) {
                    response.message = "Can't take screenshot because none camera type is not active";
                }
                else if (capture->TextureTarget == nullptr) {
                    response.message = "Can't take screenshot because texture target is null";
                }
                else
                    textureTarget = capture->TextureTarget;
            }
            else {
                response.message = "Can't take screenshot because none annotation name does not exist for this camera";
            }
        }
        else {
            capture = camera->getCaptureComponent(requests[i].image_type, false, requests[i].annotation_name);
            if (capture == nullptr) {
                response.message = "Can't take screenshot because none camera type is not active";
            }
            else if (capture->TextureTarget == nullptr) {
                response.message = "Can't take screenshot because texture target is null";
            }
            else
                textureTarget = capture->TextureTarget;
        }
        
        bool disable_gamma = false;
        if (requests[i].image_type == ImageCaptureBase::ImageType::Segmentation || requests[i].image_type == ImageCaptureBase::ImageType::Annotation)disable_gamma = true;
        render_params.push_back(std::make_shared<RenderRequest::RenderParams>(capture, textureTarget, requests[i].pixels_as_float, requests[i].compress, disable_gamma));
    }
    }

    if (nullptr == gameViewport) {
        return;
    }

    auto query_camera_pose_cb = [this, &requests, &responses, camera_snapshot]() {
        size_t count = requests.size();
        for (size_t i = 0; i < count; i++) {
            const ImageRequest& request = requests.at(i);
            ImageResponse& response = responses.at(i);
            // BEIMING patch: 只碰持锁阶段拍下的快照，且逐个复核 IsValid——
            // 回调执行时相机可能刚被热换装/重建销毁（UObject 已置 Garbage 但
            // 尚未 GC），此时跳过位姿填充，避免解引用悬空指针
            APIPCamera* camera = camera_snapshot.at(i);
            if (camera == nullptr || !IsValid(camera)) {
                continue;
            }
            auto camera_pose = camera->getPose();
            response.camera_position = camera_pose.position;
            response.camera_orientation = camera_pose.orientation;
        }
    };
    RenderRequest render_request{ gameViewport, std::move(query_camera_pose_cb) };

    render_request.getScreenshot(render_params.data(), render_results, render_params.size(), use_safe_method);

    for (unsigned int i = 0; i < requests.size(); ++i) {
        const ImageRequest& request = requests.at(i);
        ImageResponse& response = responses.at(i);

        response.camera_name = request.camera_name;
        response.time_stamp = render_results[i]->time_stamp;
        response.image_data_uint8 = std::vector<uint8_t>(render_results[i]->image_data_uint8.GetData(), render_results[i]->image_data_uint8.GetData() + render_results[i]->image_data_uint8.Num());
        response.image_data_float = std::vector<float>(render_results[i]->image_data_float.GetData(), render_results[i]->image_data_float.GetData() + render_results[i]->image_data_float.Num());

        if (use_safe_method) {
            // Currently, we don't have a way to synthronize image capturing and camera pose when safe method is used,
            APIPCamera* camera = camera_snapshot[i];
            if (camera != nullptr && IsValid(camera)) {
                msr::airlib::Pose pose = camera->getPose();
                response.camera_position = pose.position;
                response.camera_orientation = pose.orientation;
            }
        }
        response.pixels_as_float = request.pixels_as_float;
        response.compress = request.compress;
        response.width = render_results[i]->width;
        response.height = render_results[i]->height;
        response.image_type = request.image_type;
		response.annotation_name = request.annotation_name;
    }
}

bool UnrealImageCapture::updateCameraVisibility(APIPCamera* camera, const msr::airlib::ImageCaptureBase::ImageRequest& request)
{
    bool visibilityChanged = false;
    if (!camera->getCameraTypeEnabled(request.image_type, request.annotation_name)) {
        camera->setCameraTypeEnabled(request.image_type, true, request.annotation_name);
        visibilityChanged = true;
    }

    return visibilityChanged;
}

bool UnrealImageCapture::getScreenshotScreen(ImageType image_type, std::vector<uint8_t>& compressedPng)
{
    FScreenshotRequest::RequestScreenshot(false); // This is an async operation
    return true;
}

void UnrealImageCapture::addScreenCaptureHandler(UWorld* world)
{
    static bool is_installed = false;

    if (!is_installed) {
        UGameViewportClient* ViewportClient = world->GetGameViewport();
        ViewportClient->OnScreenshotCaptured().Clear();
        ViewportClient->OnScreenshotCaptured().AddLambda(
            [this](int32 SizeX, int32 SizeY, const TArray<FColor>& Bitmap) {
                // Make sure that all alpha values are opaque.
                TArray<FColor>& RefBitmap = const_cast<TArray<FColor>&>(Bitmap);
                for (auto& Color : RefBitmap)
                    Color.A = 255;

                TArray<uint8_t> last_compressed_png;
                FImageUtils::CompressImageArray(SizeX, SizeY, RefBitmap, last_compressed_png);
                last_compressed_png_ = std::vector<uint8_t>(last_compressed_png.GetData(), last_compressed_png.GetData() + last_compressed_png.Num());
            });

        is_installed = true;
    }
}
