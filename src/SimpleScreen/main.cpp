#include "C_SimpleScreen.h"
#include <QtWidgets/QApplication>

int main(int argc, char *argv[])
{
    
    //开启 Qt 高 DPI 自动缩放功能
    QApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
    //启用高清图片资源
    QApplication::setAttribute(Qt::AA_UseHighDpiPixmaps);
    //缩放取整策略
    QGuiApplication::setHighDpiScaleFactorRoundingPolicy(Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);
    
    QApplication app(argc, argv);
    C_SimpleScreen window;
    window.show();
    return app.exec();
}
