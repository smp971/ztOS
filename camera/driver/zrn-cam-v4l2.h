/* SPDX-License-Identifier: GPL-2.0 */
/* Opt-in still capture on the Crown primary rear S5K2L3. */
#include <linux/poll.h>
#include <linux/workqueue.h>
#include <media/v4l2-device.h>
#include <media/v4l2-fh.h>
#include <media/v4l2-ioctl.h>

static bool rear_v4l2;
module_param(rear_v4l2, bool, 0400);
MODULE_PARM_DESC(rear_v4l2, "Enable the experimental Crown rear RAW V4L2 node");

static bool v4l2_test_pattern = true;
module_param(v4l2_test_pattern, bool, 0400);
MODULE_PARM_DESC(v4l2_test_pattern, "Capture sensor color bars instead of a scene");

static struct v4l2_device cam_v4l2_dev;
static struct video_device cam_v4l2_video;
static DEFINE_MUTEX(cam_read_lock);
static DECLARE_WAIT_QUEUE_HEAD(cam_frame_wait);
static int cam_frame_status; /* 0 pending, 1 ready, negative errno */
static bool cam_capture_requested;
static bool cam_v4l2_opened;

static void cam_v4l2_format(struct v4l2_pix_format *pix)
{
	memset(pix, 0, sizeof(*pix));
	pix->width = SENSOR_W;
	pix->height = SENSOR_H;
	pix->pixelformat = V4L2_PIX_FMT_SGBRG10;
	pix->field = V4L2_FIELD_NONE;
	pix->bytesperline = SENSOR_W * 2;
	pix->sizeimage = FRAME_AREA;
	pix->colorspace = V4L2_COLORSPACE_RAW;
}

static int cam_v4l2_querycap(struct file *file, void *priv,
			     struct v4l2_capability *cap)
{
	strscpy((char *)cap->driver, "zrn-cam", sizeof(cap->driver));
	strscpy((char *)cap->card, "ztOS crownlte rear RAW camera", sizeof(cap->card));
	strscpy((char *)cap->bus_info, "platform:crownlte-csis0", sizeof(cap->bus_info));
	cap->device_caps = V4L2_CAP_VIDEO_CAPTURE | V4L2_CAP_READWRITE;
	cap->capabilities = cap->device_caps | V4L2_CAP_DEVICE_CAPS;
	return 0;
}

static int cam_v4l2_enum_fmt(struct file *file, void *priv,
			     struct v4l2_fmtdesc *fmt)
{
	if (fmt->type != V4L2_BUF_TYPE_VIDEO_CAPTURE || fmt->index)
		return -EINVAL;
	fmt->pixelformat = V4L2_PIX_FMT_SGBRG10;
	strscpy((char *)fmt->description, "10-bit Bayer, 16-bit container",
		sizeof(fmt->description));
	return 0;
}

static int cam_v4l2_enum_framesizes(struct file *file, void *priv,
				   struct v4l2_frmsizeenum *size)
{
	if (size->index || size->pixel_format != V4L2_PIX_FMT_SGBRG10)
		return -EINVAL;
	size->type = V4L2_FRMSIZE_TYPE_DISCRETE;
	size->discrete.width = SENSOR_W;
	size->discrete.height = SENSOR_H;
	return 0;
}

static int cam_v4l2_g_fmt(struct file *file, void *priv, struct v4l2_format *fmt)
{
	if (fmt->type != V4L2_BUF_TYPE_VIDEO_CAPTURE)
		return -EINVAL;
	cam_v4l2_format(&fmt->fmt.pix);
	return 0;
}

static const struct v4l2_ioctl_ops cam_v4l2_ioctl_ops = {
	.vidioc_querycap = cam_v4l2_querycap,
	.vidioc_enum_fmt_vid_cap = cam_v4l2_enum_fmt,
	.vidioc_enum_framesizes = cam_v4l2_enum_framesizes,
	.vidioc_g_fmt_vid_cap = cam_v4l2_g_fmt,
	.vidioc_try_fmt_vid_cap = cam_v4l2_g_fmt,
	.vidioc_s_fmt_vid_cap = cam_v4l2_g_fmt,
};

static int cam_capture_frame(void)
{
	int ret;

	if (READ_ONCE(stop_now))
		return -ESHUTDOWN;
	if (battery_mc() >= LIVE_HOT_MC)
		return -EBUSY;

	ret = crown_receiver_ready();
	if (ret)
		return ret;
	if (!top_cmu)
		top_cmu = ioremap(0x1a240000, 0x3000);
	if (!top_cmu)
		return -ENOMEM;

	ret = crown_pmic_get(false);
	if (ret)
		return ret;
	ret = crown_check_rails(&crown_rear);
	if (ret)
		goto put_pmic;

	reset_gpio = gpiod_get(ctl_dev, "reset-rear", GPIOD_OUT_LOW);
	if (IS_ERR(reset_gpio)) {
		ret = PTR_ERR(reset_gpio);
		reset_gpio = NULL;
		goto put_pmic;
	}
	ois_reset_gpio = gpiod_get(ctl_dev, "reset-ois", GPIOD_OUT_LOW);
	if (IS_ERR(ois_reset_gpio)) {
		ret = PTR_ERR(ois_reset_gpio);
		ois_reset_gpio = NULL;
		goto put_reset;
	}

	ret = power_on(&crown_rear, false);
	if (!ret)
		ret = crown_check_sensor(&crown_rear, 0x20c3);
	if (!ret)
		ret = stream_run(false, true, v4l2_test_pattern, true);
	power_off(&crown_rear);
	gpiod_put(ois_reset_gpio);
	ois_reset_gpio = NULL;
put_reset:
	gpiod_put(reset_gpio);
	reset_gpio = NULL;
put_pmic:
	crown_pmic_put();
	return ret;
}

static void cam_capture_work(struct work_struct *work)
{
	int ret;

	mutex_lock(&lock);
	result_len = 0;
	result[0] = 0;
	ret = cam_capture_frame();
	mutex_unlock(&lock);

	smp_store_release(&cam_frame_status, ret ? ret : 1);
	wake_up_interruptible(&cam_frame_wait);
}
static DECLARE_WORK(cam_capture, cam_capture_work);

static void cam_request_frame(void)
{
	if (!cam_capture_requested) {
		WRITE_ONCE(cam_frame_status, 0);
		cam_capture_requested = true;
		schedule_work(&cam_capture);
	}
}

static int cam_v4l2_open(struct file *file)
{
	int ret;

	mutex_lock(&lock);
	if (cam_v4l2_opened || READ_ONCE(stop_now)) {
		ret = -EBUSY;
	} else {
		ret = v4l2_fh_open(file);
		if (!ret)
			cam_v4l2_opened = true;
	}
	mutex_unlock(&lock);
	return ret;
}

static ssize_t cam_v4l2_read(struct file *file, char __user *ubuf,
			    size_t len, loff_t *pos)
{
	int ret;

	if (!len)
		return 0;
	if (len < FRAME_AREA)
		return -EINVAL;

	ret = mutex_lock_interruptible(&cam_read_lock);
	if (ret)
		return ret;
	cam_request_frame();
	if (!(file->f_flags & O_NONBLOCK)) {
		ret = wait_event_interruptible(cam_frame_wait, READ_ONCE(cam_frame_status));
		if (ret)
			goto out;
	}
	ret = smp_load_acquire(&cam_frame_status);
	if (!ret) {
		ret = -EAGAIN;
		goto out;
	}
	if (ret > 0) {
		if (copy_to_user(ubuf, frame + FRAME_FRONT, FRAME_AREA)) {
			ret = -EFAULT;
			goto out;
		}
		ret = FRAME_AREA;
	}
	cam_capture_requested = false;
	WRITE_ONCE(cam_frame_status, 0);
out:
	mutex_unlock(&cam_read_lock);
	return ret;
}

static __poll_t cam_v4l2_poll(struct file *file, poll_table *wait)
{
	int status;

	poll_wait(file, &cam_frame_wait, wait);
	/* A reader may hold this lock while it waits on the worker. */
	if (mutex_trylock(&cam_read_lock)) {
		cam_request_frame();
		mutex_unlock(&cam_read_lock);
	}
	status = READ_ONCE(cam_frame_status);
	if (status > 0)
		return EPOLLIN | EPOLLRDNORM;
	return status < 0 ? EPOLLERR : 0;
}

static int cam_v4l2_release(struct file *file)
{
	cancel_work_sync(&cam_capture);
	cam_capture_requested = false;
	WRITE_ONCE(cam_frame_status, 0);
	mutex_lock(&lock);
	cam_v4l2_opened = false;
	mutex_unlock(&lock);
	return v4l2_fh_release(file);
}

static const struct v4l2_file_operations cam_v4l2_fops = {
	.owner = THIS_MODULE,
	.open = cam_v4l2_open,
	.release = cam_v4l2_release,
	.read = cam_v4l2_read,
	.poll = cam_v4l2_poll,
	.unlocked_ioctl = video_ioctl2,
};

static int cam_v4l2_register(struct device *parent)
{
	int ret;

	/* This synthetic platform device has no bound driver to supply a name. */
	strscpy(cam_v4l2_dev.name, "crownlte-csis0", sizeof(cam_v4l2_dev.name));
	ret = v4l2_device_register(parent, &cam_v4l2_dev);
	if (ret)
		return ret;

	strscpy(cam_v4l2_video.name, "ztOS crownlte rear RAW camera",
		sizeof(cam_v4l2_video.name));
	cam_v4l2_video.v4l2_dev = &cam_v4l2_dev;
	cam_v4l2_video.fops = &cam_v4l2_fops;
	cam_v4l2_video.ioctl_ops = &cam_v4l2_ioctl_ops;
	cam_v4l2_video.release = video_device_release_empty;
	cam_v4l2_video.device_caps = V4L2_CAP_VIDEO_CAPTURE | V4L2_CAP_READWRITE;
	ret = video_register_device(&cam_v4l2_video, VFL_TYPE_VIDEO, -1);
	if (ret)
		v4l2_device_unregister(&cam_v4l2_dev);
	return ret;
}
