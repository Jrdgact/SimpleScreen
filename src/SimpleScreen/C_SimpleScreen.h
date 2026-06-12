#pragma once
#include <QtWidgets/QMainWindow>
#include "ui_C_SimpleScreen.h"

#include <QThread>
#include <QTimer>

extern "C" {
#include <libavformat/avformat.h>
#include <libavdevice/avdevice.h>
#include <libavcodec/avcodec.h>
#include <libavutil/opt.h>
#include <libavutil/time.h>
#include <libswscale/swscale.h>
}

class C_SimpleScreen : public QMainWindow
{
    Q_OBJECT

public:
    //构造函数
    C_SimpleScreen(QWidget *parent = nullptr);
    //析构函数
    ~C_SimpleScreen();
//私有成员函数
private:
    //初始化ui
    void InitUI();
	//录制按钮点击
	void OnButRecording();
	//停止录屏并释放资源
	void StopRecording();
	//清理Ffmpeg资源
	void CleanFfmpeg();
	//开始录屏
	bool StartRecording(const QString& qstrOutputPath, int iFps = 30);
	//录屏线程主循环，采集屏幕并编码写入视频
	void RecordingLoop();
	//暂停按钮点击
	void OnButPause();
	
//私有成员变量
private:
    Ui::C_SimpleScreenClass ui;

	//是否处于录制状态
	bool m_bRecording;
	//录屏线程对象
	QThread* m_pThread;
	//暂停控制变量
	std::atomic<bool> m_bPause;

	//输出路径
	QString m_qstrOutputPath;
	//帧数
	int m_iFps;

	//FFmpeg 上下文和结构
	//输入上下文
	AVFormatContext* m_InputCtx;
	//输出上下文
	AVFormatContext* m_OutputCtx;
	//视频编码器上下文
	AVCodecContext* m_EncoderCtx;
	//输出视频流
	AVStream* m_OutStream;
	//像素格式转换上下文
	SwsContext* m_SwsCtx;

	//控制最大时间(暂停重新计算)
	QTimer m_TimeMax;
};

