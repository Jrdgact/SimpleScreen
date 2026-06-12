#include "C_SimpleScreen.h"
#include <QScreen>
#include <QGuiApplication>
#include <QFileInfo>
#include <QMessageBox>
#include <QDesktopServices>
#include <QDir>
#include <QDateTime>

//构造函数
C_SimpleScreen::C_SimpleScreen(QWidget *parent)
    : QMainWindow(parent),
    m_bRecording(false),
    m_pThread(nullptr),
    m_InputCtx(nullptr),
    m_OutputCtx(nullptr),
    m_EncoderCtx(nullptr),
    m_OutStream(nullptr),
    m_SwsCtx(nullptr),
    m_bPause(false)
{
    ui.setupUi(this);
    //注册 FFmpeg 所有设备
    avdevice_register_all();

    //初始化ui
    InitUI();
}

//析构函数
C_SimpleScreen::~C_SimpleScreen()
{
	//停止录屏并释放资源
	StopRecording();
}

//初始化ui
void C_SimpleScreen::InitUI()
{
    //绑定屏幕录制按钮
    connect(ui.but_recoder, &QPushButton::clicked, this, &C_SimpleScreen::OnButRecording);
	//绑定暂停录制按钮
	connect(ui.but_pause, &QPushButton::clicked, this, &C_SimpleScreen::OnButPause);

    //设置最大录制时间为半小时
    m_TimeMax.setInterval(1800000);
    m_TimeMax.setSingleShot(true);
    //超过半小时自动结束录制
    connect(&m_TimeMax, &QTimer::timeout, this, &C_SimpleScreen::OnButRecording);

}

//录制按钮点击
void C_SimpleScreen::OnButRecording()
{
	if (m_bRecording)
	{
		StopRecording();
		//结束计时
		m_TimeMax.stop();

		ui.but_recoder->setText(QString::fromLocal8Bit("屏幕录制"));
		//关闭提示框
		//m_pHint->hide();
	}
	else {
		//获取当前程序目录下存放录屏文件的文件夹
		QString qstr_exe_dir = QCoreApplication::applicationDirPath();
		QString qstr_file_path = qstr_exe_dir + QString::fromLocal8Bit("\\ScreenRecorder\\");

		QDir dir(qstr_file_path);
		if (!dir.exists())
		{
			dir.mkpath(qstr_file_path);
		}

		QString qstr_name = "";
		//如果没输入文件名，文件就以时间+用户id命名
		if (qstr_name.isEmpty())
		{
			QDateTime datetime_now = QDateTime::currentDateTime();
			//qstr_name = datetime_now.toString("yyyyMMddhhmmss-") + qstr_user_id + QString::fromLocal8Bit(".mp4");
			qstr_name = datetime_now.toString("SCyyyy-MM-dd-hh-mm-ss") + QString::fromLocal8Bit(".mp4");
		}
		else
		{
			qstr_name += ".mp4";
		}
		qstr_file_path += qstr_name;
		StartRecording(qstr_file_path, 30);
		ui.but_recoder->setText(QString::fromLocal8Bit("结束录制"));

		//开始计时
		m_TimeMax.start();
		//打开提示框
		//m_pHint->show();
	}



}

//停止录屏并释放资源
void C_SimpleScreen::StopRecording()
{
	m_bRecording = false;
	if (m_pThread)
	{
		m_pThread->quit();
		m_pThread->wait();
		delete m_pThread;
		m_pThread = nullptr;
	}

	//清理Ffmpeg资源
	CleanFfmpeg();
}

//清理Ffmpeg资源
void C_SimpleScreen::CleanFfmpeg()
{
	if (m_OutputCtx)
	{
		if (!(m_OutputCtx->oformat->flags & AVFMT_NOFILE))
		{
			avio_close(m_OutputCtx->pb);
		}
		avformat_free_context(m_OutputCtx);
		m_OutputCtx = nullptr;
	}

	if (m_InputCtx)
	{
		avformat_close_input(&m_InputCtx);
		m_InputCtx = nullptr;
	}

	if (m_EncoderCtx)
	{
		avcodec_free_context(&m_EncoderCtx);
		m_EncoderCtx = nullptr;
	}

	if (m_SwsCtx)
	{
		sws_freeContext(m_SwsCtx);
		m_SwsCtx = nullptr;
	}
}

//开始录屏
bool C_SimpleScreen::StartRecording(const QString& qstrOutputPath, int iFps)
{
	if (m_bRecording)
		return false;

	m_qstrOutputPath = qstrOutputPath;
	m_iFps = iFps;
	m_bRecording = true;

	//创建录制线程并开始执行
	m_pThread = QThread::create([this]() {RecordingLoop(); });
	m_pThread->start();
	return true;

}

//录屏线程主循环，采集屏幕并编码写入视频
void C_SimpleScreen::RecordingLoop()
{
	//获取当前平台屏幕输入格式
	QString qstr_format_name = "gdigrab";
	//获取当前平台的屏幕输入设备名称
	QString qstr_device_name = "desktop";

	// 设置帧率、分辨率参数
	AVDictionary* options = nullptr;
	av_dict_set(&options, "framerate", QString::number(m_iFps).toUtf8().constData(), 0);

	//查找输入格式
	const AVInputFormat* p_input_fmt = av_find_input_format(qstr_format_name.toUtf8().constData());
	if (!p_input_fmt)
	{
		return;
	}

	//打开输入设备(桌面)
	if (avformat_open_input(&m_InputCtx, qstr_device_name.toUtf8().constData(), p_input_fmt, &options) < 0)
	{
		return;
	}
	av_dict_free(&options);

	//遍历已打开的上下文，探测并补全所有流的详细信息
	avformat_find_stream_info(m_InputCtx, nullptr);

	//查找视频流索引
	int i_video_stream_index = -1;
	for (unsigned int i = 0; i < m_InputCtx->nb_streams; ++i)
	{
		if (m_InputCtx->streams[i]->codecpar->codec_type == AVMEDIA_TYPE_VIDEO)
		{
			i_video_stream_index = i;
			break;
		}
	}
	if (i_video_stream_index < 0)
	{
		return;
	}

	//获取输入参数并创建解码器
	AVCodecParameters* p_incodecpar = m_InputCtx->streams[i_video_stream_index]->codecpar;//获取输入流参数
	const AVCodec* decoder = avcodec_find_decoder(p_incodecpar->codec_id);//查找解码器
	AVCodecContext* p_decoder_ctx = avcodec_alloc_context3(decoder);//创建解码器上下文
	avcodec_parameters_to_context(p_decoder_ctx, p_incodecpar);//拷贝参数
	avcodec_open2(p_decoder_ctx, decoder, nullptr);//打开解码器

	//找到 H.264 编码器
	const AVCodec* p_encoder = avcodec_find_encoder(AV_CODEC_ID_H264);
	if (!p_encoder)
	{
		return;
	}

	//配置编码器参数
	m_EncoderCtx = avcodec_alloc_context3(p_encoder);//设置编码器上下文
	m_EncoderCtx->width = p_incodecpar->width;
	m_EncoderCtx->height = p_incodecpar->height;
	m_EncoderCtx->pix_fmt = AV_PIX_FMT_YUV420P;
	m_EncoderCtx->time_base = AVRational{ 1, m_iFps };//时间基
	m_EncoderCtx->framerate = AVRational{ m_iFps, 1 };//帧率
	m_EncoderCtx->bit_rate = 8000000;//码率
	m_EncoderCtx->gop_size = m_iFps * 2;     // 1秒一个I帧
	m_EncoderCtx->max_b_frames = 0;      // 不使用B帧

	//打开编码器
	avcodec_open2(m_EncoderCtx, p_encoder, nullptr);

	//初始化像素格式转换器
	m_SwsCtx = sws_getContext(
		p_decoder_ctx->width, p_decoder_ctx->height, p_decoder_ctx->pix_fmt,
		m_EncoderCtx->width, m_EncoderCtx->height, m_EncoderCtx->pix_fmt,
		SWS_BICUBIC, nullptr, nullptr, nullptr);

	//创建输出上下文(例如 mp4 文件)
	avformat_alloc_output_context2(&m_OutputCtx, nullptr, nullptr, m_qstrOutputPath.toUtf8().constData());
	m_OutStream = avformat_new_stream(m_OutputCtx, p_encoder);
	avcodec_parameters_from_context(m_OutStream->codecpar, m_EncoderCtx);
	m_OutStream->time_base = m_EncoderCtx->time_base;

	//打开输出文件
	if (!(m_OutputCtx->oformat->flags & AVFMT_NOFILE))
	{
		avio_open(&m_OutputCtx->pb, m_qstrOutputPath.toUtf8().constData(), AVIO_FLAG_WRITE);
	}

	//写文件头
	avformat_write_header(m_OutputCtx, nullptr);

	AVPacket input_pkt;
	AVFrame* p_frame = av_frame_alloc();
	AVFrame* p_yuv_frame = av_frame_alloc();
	p_yuv_frame->format = m_EncoderCtx->pix_fmt;
	p_yuv_frame->width = m_EncoderCtx->width;
	p_yuv_frame->height = m_EncoderCtx->height;
	av_frame_get_buffer(p_yuv_frame, 32);

	int64_t ptsCounter = 0;
	while (m_bRecording)
	{
		//如果暂停
		if (m_bPause)
		{
			QThread::msleep(10);
			continue;
		}
		if (av_read_frame(m_InputCtx, &input_pkt) >= 0)
		{
			if (input_pkt.stream_index == i_video_stream_index)
			{
				if (avcodec_send_packet(p_decoder_ctx, &input_pkt) == 0)
				{
					while (avcodec_receive_frame(p_decoder_ctx, p_frame) == 0)
					{
						//转换为 YUV420p
						sws_scale(m_SwsCtx, p_frame->data, p_frame->linesize, 0, p_frame->height, p_yuv_frame->data, p_yuv_frame->linesize);

						p_yuv_frame->pts = ptsCounter++;
						//编码
						if (avcodec_send_frame(m_EncoderCtx, p_yuv_frame) == 0)
						{
							AVPacket* enc_pkt = av_packet_alloc();

							while (avcodec_receive_packet(m_EncoderCtx, enc_pkt) == 0)
							{
								enc_pkt->stream_index = m_OutStream->index;
								enc_pkt->pts = av_rescale_q(enc_pkt->pts, m_EncoderCtx->time_base, m_OutStream->time_base);
								enc_pkt->dts = av_rescale_q(enc_pkt->dts, m_EncoderCtx->time_base, m_OutStream->time_base);
								enc_pkt->duration = av_rescale_q(enc_pkt->duration, m_EncoderCtx->time_base, m_OutStream->time_base);
								av_interleaved_write_frame(m_OutputCtx, enc_pkt);
								av_packet_unref(enc_pkt);
							}
						}
					}
				}
				av_packet_unref(&input_pkt);
			}
		}
		else {
			break;
		}
	}

	//刷新编码器缓存帧
	avcodec_send_frame(m_EncoderCtx, nullptr);
	AVPacket* flush_pkt = av_packet_alloc();
	while (avcodec_receive_packet(m_EncoderCtx, flush_pkt) == 0)
	{
		flush_pkt->stream_index = m_OutStream->index;
		flush_pkt->pts = av_rescale_q(flush_pkt->pts, m_EncoderCtx->time_base, m_OutStream->time_base);
		flush_pkt->dts = av_rescale_q(flush_pkt->dts, m_EncoderCtx->time_base, m_OutStream->time_base);
		flush_pkt->duration = av_rescale_q(flush_pkt->duration, m_EncoderCtx->time_base, m_OutStream->time_base);
		av_interleaved_write_frame(m_OutputCtx, flush_pkt);
		av_packet_unref(flush_pkt);
	}


	//写入文件尾
	av_write_trailer(m_OutputCtx);

	//清理中间帧资源
	av_frame_free(&p_frame);
	av_frame_free(&p_yuv_frame);
	avcodec_free_context(&p_decoder_ctx);
}

//暂停按钮点击
void C_SimpleScreen::OnButPause()
{
	//处于暂停状态
	if (m_bPause)
	{
		m_bPause = false;
		ui.but_pause->setText(QString::fromLocal8Bit("暂停"));
		//计时器继续计时
		m_TimeMax.stop();
	}
	//处于录制状态
	else
	{
		m_bPause = true;
		ui.but_pause->setText(QString::fromLocal8Bit("继续"));
		//计时器暂停计时
		m_TimeMax.start();
	}
}

