#include <glibmm/main.h>
#include <gui/common.h>
#include <gtkmm/separator.h>
#include <gui/main_window.h>
namespace ec::view {

Gtk::PopoverMenu* MainWindow::createCaptureMenu() {
  auto* menu = Gtk::make_managed<Gtk::PopoverMenu>();
  auto* box  = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 4);
 
   btn_screenshot_.signal_clicked().connect([this, menu]() {
     menu->popdown();
     onSaveScreenshot();
   });
   btn_screencast_.signal_clicked().connect([this, menu]() {
     menu->popdown();
     onSaveScreencast(false);
   });
   btn_screencast_preview_.signal_clicked().connect([this, menu]() {
     menu->popdown();
     onSaveScreencast(true);
   });
    btn_raytrace_.signal_clicked().connect([this, menu]() {
    menu->popdown();
    onRaytraceClicked();
  });
   box->append(btn_screenshot_);
   box->append(btn_screencast_);
   box->append(btn_screencast_preview_);
   box->append(btn_raytrace_);

  menu->set_child(*box);
  return menu;
}

bool MainWindow::on_framecapture_timeout(bool rotate) {
  screencast_bar_.set_text(
      std::to_string(static_cast<int>(screencast_frames_left_) / kGifFps) +
      "s left");
  screencast_bar_.set_fraction(static_cast<double>(screencast_frames_left_) /
                               kGifTotalFrames);

  if (--screencast_frames_left_ == 0) {
    const int viewport_scale = gl_canvas_.get_scale_factor();
    save_file_dialog(*this, "Save screencast", "screencast.gif",
                     {{"GIF image", "*.gif"}},
                     [this, viewport_scale](std::string path) {
                       onScreencastPathChosen(viewport_scale, std::move(path));
                     });
    viewport_size_unlock();
    return false;  // stop the timer
  }

  constexpr float bump_yaw = (360.0f / kGifTotalFrames) * M_PI / 180.0f;
  if (rotate) ctl_.OrbitCamera(0.0f, bump_yaw);
  screencast_frames_.push_back(gl_canvas_.CaptureFrame());
  return true;
}

void MainWindow::onScreencastPathChosen(int viewport_scale, std::string path) {
  if (path.empty()) {
    LOG_INFO("GUI", "Saving screencast failed: no path given");
    // screencast_bar_.set_opacity(0);
  screencast_bar_.set_visible(false);
    btn_capture_.set_sensitive();
    return;
  }

  screencast_bar_.set_text("Saving GIF...");
  btn_capture_.set_sensitive(false);
  save_pulse_timer_ = Glib::signal_timeout().connect(
      [this]() {
        screencast_bar_.pulse();
        return true;
      },
      80);

  const int w = gl_canvas_.get_width() * viewport_scale;
  const int h = gl_canvas_.get_height() * viewport_scale;

  worker_ = std::jthread{[this, w, h, sp = std::move(path)] {
    create_and_save_gif(w, h, sp);
    Glib::signal_idle().connect([this]() -> bool {
      onScreencastGifReady();
      return false;
    });
  }};

  LOG_INFO("GUI", "[worker_ thread] started GIF creation");
}

void MainWindow::onScreencastGifReady() {
  save_pulse_timer_.disconnect();
  // screencast_bar_.set_opacity(0);
  screencast_bar_.set_visible(false);
  btn_capture_.set_sensitive(true);
  viewport_size_unlock();
}
bool MainWindow::on_autosave_timeout() {
  // TODO: barab00lka - use Glib::Dispathcher for this
  if (ctl_.SaveSettings()) {
    LOG_INFO("GUI", "check autosave event: cfg updated");
  }
  return true;
}

void MainWindow::onSaveScreenshot() {
  const int scale = gl_canvas_.get_scale_factor();
  const int width = gl_canvas_.get_width() * scale;
  const int height = gl_canvas_.get_height() * scale;
  if (width <= 0 || height <= 0) {
    LOG_ERR("GUI", "Unable to capture frame: invalid canvas size");
    return;
  }
  Vector<uint8_t> frame = gl_canvas_.CaptureFrame();
  if (frame.empty()) {
    LOG_WARN("GUI", "Unable to capture frame");
    return;
  }

  save_file_dialog(
      *this, "Save screenshot", "screenshot.png",
      {{"PNG image", "*.png"}, {"JPEG image", "*.jpg"}, {"BMP image", "*.bmp"}},
      [this, frame = std::move(frame), width, height](std::string path) {
        onScreenshotPathChosen(std::move(frame), width, height,
                               std::move(path));
      });
}

void MainWindow::onScreenshotPathChosen(Vector<uint8_t> frame, int width,
                                        int height, std::string path) {
  if (path.empty()) {
    LOG_INFO("GUI", "Saving screenshot failed: no path given");
    return;
  }
  try {
    const std::string final_path =
        save_rgba_image(path, ".png", frame.data(), width, height,
                        /*flip_vertically=*/true);
    LOG_WARN("GUI", "Saved to: " + final_path);
  } catch (const std::exception& e) {
    LOG_ERR("GUI", std::string("Save failed: ") + e.what());
  }
}

void MainWindow::onSaveScreencast(bool rotate) {
  if (screencast_timer_.connected()) return;
  if (kGifFps <= 0 || kGifDurationSeconds <= 0) return;

  btn_capture_.set_sensitive(false);

  viewport_size_lock();
  screencast_frames_.clear();
  screencast_frames_left_ = kGifTotalFrames;
  screencast_bar_.set_visible();
  if (rotate) ctl_.OrbitCamera();
  screencast_timer_ = Glib::signal_timeout().connect(
      sigc::bind(sigc::mem_fun(*this, &MainWindow::on_framecapture_timeout),
                 rotate),
      kGifFrameIntervalMs);
}
}  // namespace ec::view
