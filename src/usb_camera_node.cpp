#include <rclcpp/rclcpp.hpp>
#include <sensor_msgs/msg/image.hpp>
#include <sensor_msgs/msg/camera_info.hpp>
#include <cv_bridge/cv_bridge.h>
#include <opencv2/opencv.hpp>
#include <image_transport/image_transport.hpp>
#include <camera_info_manager/camera_info_manager.hpp>

#include <memory>
#include <string>

using namespace std::chrono_literals;

class USBCameraNode : public rclcpp::Node
{
public:
    USBCameraNode() : Node("usb_camera_node")
    {
        // 声明参数
        this->declare_parameter("camera_id", 0);
        this->declare_parameter("frame_rate", 30);
        this->declare_parameter("frame_width", 640);
        this->declare_parameter("frame_height", 480);
        this->declare_parameter("camera_name", "usb_camera");
        this->declare_parameter("camera_info_url", "");
        this->declare_parameter("show_image", false);

        // 获取参数值
        camera_id_ = this->get_parameter("camera_id").as_int();
        frame_rate_ = this->get_parameter("frame_rate").as_int();
        frame_width_ = this->get_parameter("frame_width").as_int();
        frame_height_ = this->get_parameter("frame_height").as_int();
        camera_name_ = this->get_parameter("camera_name").as_string();
        camera_info_url_ = this->get_parameter("camera_info_url").as_string();
        show_image_ = this->get_parameter("show_image").as_bool();

        RCLCPP_INFO(this->get_logger(), "USB Camera node started successfully");
        RCLCPP_INFO(this->get_logger(), "Camera ID: %d, Resolution: %dx%d, Frame rate: %d",
                    camera_id_, frame_width_, frame_height_, frame_rate_);

        init_timer_ = this->create_wall_timer(
            std::chrono::milliseconds(10),
            [this]()
            {
                this->initImageTransport();
                this->init_timer_->cancel(); // 只执行一次
            });
    }

    ~USBCameraNode()
    {
        if (cap_.isOpened())
        {
            cap_.release();
        }
    }

private:
    void initImageTransport()
    {
        // 创建发布者
        try
        {
            // 创建图像传输
            image_transport_ = std::make_shared<image_transport::ImageTransport>(shared_from_this());
            image_pub_ = image_transport_->advertise("image_raw", 1);
            RCLCPP_INFO(this->get_logger(), "image transport started successfully");
        }
        catch (const std::exception &e)
        {
            RCLCPP_FATAL(rclcpp::get_logger("usb_camera_node"), "Exception in class: %s", e.what());
        }
        camera_info_pub_ = this->create_publisher<sensor_msgs::msg::CameraInfo>("camera_info", 10);

        // 初始化相机信息管理器
        camera_info_manager_ = std::make_shared<camera_info_manager::CameraInfoManager>(this, camera_name_);
        if (!camera_info_url_.empty())
        {
            if (!camera_info_manager_->loadCameraInfo(camera_info_url_))
            {
                RCLCPP_WARN(this->get_logger(), "Failed to load camera info from URL: %s", camera_info_url_.c_str());
            }
        }

        // 初始化摄像头
        if (!initialize_camera())
        {
            RCLCPP_ERROR(this->get_logger(), "Failed to initialize USB camera");
            rclcpp::shutdown();
            return;
        }

        // 创建定时器用于发布图像
        timer_ = this->create_wall_timer(
            std::chrono::milliseconds(1000 / frame_rate_),
            std::bind(&USBCameraNode::publish_image, this));
    }

    bool initialize_camera()
    {
        // 打开摄像头
        cap_.open(camera_id_);
        if (!cap_.isOpened())
        {
            RCLCPP_ERROR(this->get_logger(), "Cannot open USB camera with ID: %d", camera_id_);
            return false;
        }

        // 设置摄像头参数
        cap_.set(cv::CAP_PROP_FRAME_WIDTH, frame_width_);
        cap_.set(cv::CAP_PROP_FRAME_HEIGHT, frame_height_);
        cap_.set(cv::CAP_PROP_FPS, frame_rate_);
        cap_.set(cv::CAP_PROP_BUFFERSIZE, 1); // 减少缓冲区大小以降低延迟

        // 验证实际设置的分辨率
        double actual_width = cap_.get(cv::CAP_PROP_FRAME_WIDTH);
        double actual_height = cap_.get(cv::CAP_PROP_FRAME_HEIGHT);
        double actual_fps = cap_.get(cv::CAP_PROP_FPS);

        RCLCPP_INFO(this->get_logger(), "Camera actual resolution: %.0fx%.0f, FPS: %.2f",
                    actual_width, actual_height, actual_fps);

        // 检查摄像头是否真的可以读取帧
        cv::Mat test_frame;
        if (!cap_.read(test_frame) || test_frame.empty())
        {
            RCLCPP_ERROR(this->get_logger(), "Cannot read frames from USB camera");
            return false;
        }

        RCLCPP_INFO(this->get_logger(), "Camera initialized successfully");
        return true;
    }

    void publish_image()
    {
        if (!cap_.isOpened())
        {
            RCLCPP_ERROR(this->get_logger(), "Camera is not opened");
            return;
        }

        cv::Mat frame;
        cap_ >> frame; // 读取一帧

        if (frame.empty())
        {
            RCLCPP_WARN(this->get_logger(), "Empty frame received from camera");
            return;
        }

        // 转换图像格式并发布
        try
        {
            auto msg = cv_bridge::CvImage(std_msgs::msg::Header(), "bgr8", frame).toImageMsg();
            msg->header.stamp = this->now();
            msg->header.frame_id = camera_name_ + "_optical_frame";

            // 发布图像
            image_pub_.publish(msg);

            // 发布相机信息
            auto camera_info = camera_info_manager_->getCameraInfo();
            camera_info.header = msg->header;
            camera_info_pub_->publish(camera_info);

            // 显示图像（如果启用）
            if (show_image_)
            {
                cv::imshow("USB Camera", frame);
                cv::waitKey(1);
            }

            // 记录发布状态（减少日志频率）
            static int count = 0;
            if (++count % 100 == 0)
            {
                RCLCPP_DEBUG(this->get_logger(), "Published frame %d", count);
            }
        }
        catch (const cv_bridge::Exception &e)
        {
            RCLCPP_ERROR(this->get_logger(), "CV bridge error: %s", e.what());
        }
    }

    // 成员变量
    cv::VideoCapture cap_;

    std::shared_ptr<image_transport::ImageTransport> image_transport_;
    image_transport::Publisher image_pub_;
    rclcpp::Publisher<sensor_msgs::msg::CameraInfo>::SharedPtr camera_info_pub_;
    std::shared_ptr<camera_info_manager::CameraInfoManager> camera_info_manager_;
    rclcpp::TimerBase::SharedPtr timer_;
    rclcpp::TimerBase::SharedPtr init_timer_;

    int camera_id_;
    int frame_rate_;
    int frame_width_;
    int frame_height_;
    std::string camera_name_;
    std::string camera_info_url_;
    bool show_image_;
};

int main(int argc, char **argv)
{
    rclcpp::init(argc, argv);

    try
    {

        auto node = std::make_shared<USBCameraNode>();
        rclcpp::spin(node);
    }
    catch (const std::exception &e)
    {
        RCLCPP_FATAL(rclcpp::get_logger("usb_camera_node"), "Exception in main: %s", e.what());
        return 1;
    }

    rclcpp::shutdown();

    // 关闭所有OpenCV窗口
    cv::destroyAllWindows();

    return 0;
}