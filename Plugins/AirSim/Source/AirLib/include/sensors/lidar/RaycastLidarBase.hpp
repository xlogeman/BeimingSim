// BEIMING patch: 自研碰撞射线雷达基类（数据容器），模式对齐 GPULidarBase。

#ifndef msr_airlib_RaycastLidarBase_hpp
#define msr_airlib_RaycastLidarBase_hpp

#include "sensors/SensorBase.hpp"

namespace msr
{
namespace airlib
{

    class RaycastLidarBase : public SensorBase
    {
    public:
        RaycastLidarBase(const std::string& sensor_name = "")
            : SensorBase(sensor_name)
        {}

    public:
        virtual void reportState(StateReporter& reporter) override
        {
            //call base
            UpdatableObject::reportState(reporter);

            reporter.writeValue("RaycastLidar-Timestamp", output_.time_stamp);
            reporter.writeValue("RaycastLidar-NumPoints", static_cast<int>(output_.point_cloud.size() / 5));
        }

        const RaycastLidarData& getOutput() const
        {
            return output_;
        }

    protected:
        void setOutput(const RaycastLidarData& output)
        {
            output_ = output;
        }

    private:
        RaycastLidarData output_;
    };

}
} //namespace
#endif
