from launch import LaunchDescription
from launch_ros.actions import Node
from launch.actions import DeclareLaunchArgument
from launch.substitutions import LaunchConfiguration

def generate_launch_description():
    return LaunchDescription([
        # 定义启动参数
        DeclareLaunchArgument(
            'camera_id',
            default_value='0',
            description='USB camera device ID'
        ),
        DeclareLaunchArgument(
            'frame_rate',
            default_value='30',
            description='Camera frame rate'
        ),
        DeclareLaunchArgument(
            'frame_width',
            default_value='640',
            description='Image width'
        ),
        DeclareLaunchArgument(
            'frame_height',
            default_value='480',
            description='Image height'
        ),
        DeclareLaunchArgument(
            'show_image',
            default_value='false',
            description='Whether to show image window'
        ),
        
        # 启动摄像头节点
        Node(
            package='usb_camera_driver_node',
            executable='usb_camera_node',
            name='usb_camera_node',
            output='screen',
            parameters=[{
                'camera_id': LaunchConfiguration('camera_id'),
                'frame_rate': LaunchConfiguration('frame_rate'),
                'frame_width': LaunchConfiguration('frame_width'),
                'frame_height': LaunchConfiguration('frame_height'),
                'show_image': LaunchConfiguration('show_image'),
                'camera_name': 'usb_camera',
            }]
        ),
    ])