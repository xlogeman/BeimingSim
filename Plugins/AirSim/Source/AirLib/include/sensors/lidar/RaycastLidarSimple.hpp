// BEIMING patch: 自研碰撞射线雷达逻辑层。
// 模式对齐 LidarSimple（每 tick 传入 lidar/vehicle 相对位姿，分帧累积），输出为
// 6 floats/点布局（x,y,z + rgb + intensity + 圈内相对时间）。getPointCloud 由 UE 侧
// （UnrealRaycastLidarSensor）
// 用碰撞场景查询实现，本层不依赖任何渲染资源，也无 Actor 需要管理。

#ifndef msr_airlib_RaycastLidar_hpp
#define msr_airlib_RaycastLidar_hpp

#include "common/Common.hpp"
#include "RaycastLidarSimpleParams.hpp"
#include "RaycastLidarBase.hpp"
#include "common/DelayLine.hpp"
#include "common/FrequencyLimiter.hpp"

namespace msr
{
namespace airlib
{

    class RaycastLidarSimple : public RaycastLidarBase
    {
    public:
        RaycastLidarSimple(const AirSimSettings::RaycastLidarSetting& setting = AirSimSettings::RaycastLidarSetting())
            : RaycastLidarBase(setting.sensor_name)
        {
            // initialize params
            params_.initializeFromSettings(setting);

            //initialize frequency limiter
            freq_limiter_.initialize(params_.update_frequency, params_.startup_delay, false);
        }

        //*** Start: UpdatableState implementation ***//
        virtual void resetImplementation() override
        {
            RaycastLidarBase::reset();
            freq_limiter_.reset();
            last_time_ = clock()->nowNanos();

            updateOutput();
        }

        virtual void update(float delta = 0) override
        {
            RaycastLidarBase::update(delta);

            freq_limiter_.update(delta);

            if (freq_limiter_.isWaitComplete()) {
                updateOutput();
            }
        }

        virtual void reportState(StateReporter& reporter) override
        {
            //call base
            RaycastLidarBase::reportState(reporter);

            reporter.writeValue("RaycastLidar-NumChannels", params_.number_of_channels);
            reporter.writeValue("RaycastLidar-Range", params_.range);
            reporter.writeValue("RaycastLidar-MeasurementsPerCycle", params_.measurement_per_cycle);
            reporter.writeValue("RaycastLidar-HorizontalRotationFrequency", params_.horizontal_rotation_frequency);
            reporter.writeValue("RaycastLidar-VFOV-Upper", params_.vertical_FOV_upper);
            reporter.writeValue("RaycastLidar-VFOV-Lower", params_.vertical_FOV_lower);
            reporter.writeValue("RaycastLidar-HFOV-Start", params_.horizontal_FOV_start);
            reporter.writeValue("RaycastLidar-HFOV-End", params_.horizontal_FOV_end);
        }
        //*** End: UpdatableState implementation ***//

        virtual ~RaycastLidarSimple() = default;

        const RaycastLidarSimpleParams& getParams() const
        {
            return params_;
        }

        virtual bool setPose(const Pose& pose) const override
        {
            params_.relative_pose = pose;

            float pitch, roll, yaw;
            VectorMath::toEulerianAngle(pose.orientation, pitch, roll, yaw);
            params_.pitch = Utils::radiansToDegrees(pitch);
            params_.roll = Utils::radiansToDegrees(roll);
            params_.yaw = Utils::radiansToDegrees(yaw);

            // no Unreal actor backing this sensor: next getPointCloud() simply
            // reads the updated relative_pose
            return true;
        }

    protected:
        // point_cloud_temp accumulates the in-progress cycle; point_cloud_final
        // receives a completed cycle (6 floats per point, sensor frame NED, meters;
        virtual bool getPointCloud(const Pose& lidar_pose, const Pose& vehicle_pose,
            TTimeDelta delta_time, vector<real_T>& point_cloud_temp, vector<real_T>& point_cloud_final) = 0;

        virtual void pause(const bool is_paused) = 0;

        // Called on every update before getPointCloud, with the same relative poses
        virtual void updatePose(const Pose& lidar_pose, const Pose& vehicle_pose)
        {
            unused(lidar_pose);
            unused(vehicle_pose);
        }

        // pose reported when external && external_ned, in local NED
        virtual void getLocalPose(Pose& sensor_pose) = 0;

    private: //methods
        void updateOutput()
        {
            TTimeDelta delta_time = clock()->updateSince(last_time_);

            const GroundTruth& ground_truth = getGroundTruth();
            Pose const pose_offset = params_.external ? Pose() : ground_truth.kinematics->pose;

            updatePose(params_.relative_pose, pose_offset);

            bool refresh = getPointCloud(params_.relative_pose, // relative lidar pose
                pose_offset,                                    // vehicle pose offset (identity for external)
                delta_time,
                point_cloud_temp_, point_cloud_);

            if (refresh) {
                RaycastLidarData output;
                output.point_cloud = point_cloud_;
                output.time_stamp = clock()->nowNanos();
                if (params_.external && params_.external_ned) {
                    getLocalPose(output.pose);
                }
                else {
                    output.pose = params_.relative_pose;
                }
                setOutput(output);
                last_time_ = output.time_stamp;
            }
            else {
                last_time_ = clock()->nowNanos();
            }
        }

    private:
        mutable RaycastLidarSimpleParams params_;
        vector<real_T> point_cloud_;
        vector<real_T> point_cloud_temp_;

        FrequencyLimiter freq_limiter_;
        TTimePoint last_time_;
    };
}
} //namespace
#endif
