#ifndef GUI_MAIN_WINDOW_H_
#define GUI_MAIN_WINDOW_H_

#include <containers/ec_list.h>
#include <controller/scene_controller.h>
#include <gdkmm/rgba.h>
#include <gtkmm/adjustment.h>
#include <gtkmm/applicationwindow.h>
#include <gtkmm/box.h>
#include <gtkmm/button.h>
#include <gtkmm/headerbar.h>
#include <gtkmm/label.h>
#include <gtkmm/menubutton.h>
#include <gtkmm/overlay.h>
#include <gtkmm/popovermenu.h>
#include <gtkmm/progressbar.h>
#include <gtkmm/revealer.h>
#include <gtkmm/stack.h>
#include <gtkmm/stackswitcher.h>
#include <gtkmm/togglebutton.h>
#include <gui/defines.h>
#include <gui/glarea_widget.h>
#include <gui/hud_widget.h>
#include <gui/lighting_widget.h>
#include <gui/preview_window.h>
#include <gui/styling_widget.h>
#include <misc/logger.h>

#include <thread>

namespace ec::view {

using ec::List;

class MainWindow : public Gtk::ApplicationWindow {
 public:
  explicit MainWindow(int argc, char* argv[]);
  ~MainWindow() = default;

 protected:
  void onRotateAround(kAxis axis, const Glib::RefPtr<Gtk::Adjustment>& adj);
  void onMove(kAxis axis, const Glib::RefPtr<Gtk::Adjustment> p_adj);
  void onScaleChange(const Glib::RefPtr<Gtk::Adjustment>& adj);
  void onImportClicked();
  void onSaveScreenshot();
  void onSaveScreencast(bool rotate = false);
  void onRemoveSelected();
  void onRaytraceClicked();
  void onAddPrimitive(model::PrimitiveKind kind);
  void onImportPathChosen(std::string path);
  void onScreenshotPathChosen(Vector<uint8_t> frame, int width, int height,
                              std::string path);
  void onRaytraceResolutionChosen(std::pair<int, int> res);
  void onRaytracePathChosen(int width, int height, std::string requested);
  void onScreencastPathChosen(int viewport_scale, std::string path);
  void onScreencastGifReady();

 private:
  // TODO encapsulation; make separate class AffineWidget
  Gtk::Popover* createObjectsPopover();
  Gtk::Box* createAxisSliderBox(kAxis axis,
                                Glib::RefPtr<Gtk::Adjustment>& p_adj);
  Gtk::Box* createMovementField(kAxis axis,
                                Glib::RefPtr<Gtk::Adjustment>& p_adj,
                                const float initial = 0.0f);
  Gtk::Box* createAffineControls();
  Gtk::PopoverMenu* createCaptureMenu();
  Gtk::PopoverMenu* createPrimitiveMenu();

 private:
  void update_hud();
  void refresh_objects_list();
  void setup_gesture_controls();
  void setup_pinch_zoom();
  void setup_scroll_controls();
  void setup_gesture_drag();
  void sync_affine_params();
  void sync_style_params();
  void create_and_save_gif(const int px_w, const int px_h,
                           const std::string& path);
  std::string config_path_from_args(int argc, char** argv);
  bool on_framecapture_timeout(bool rotate = false);
  // TODO: barab00lka - some details
  // add --autosave-timeout cmdline arg (in seconds).
  // 0=disable  autosaving completely, negative=error
  bool on_autosave_timeout();
  void viewport_size_lock();
  void viewport_size_unlock();

 private:
  // Controller owns SceneSettings + Mesh. View talks only to it.
  ctl::SceneController ctl_;

  // Presenter area
  GLAreaWidget gl_canvas_;
  HUDWidget overlay_{kHideHudKey, gl_canvas_};
  StylingWidget st_widget_{ctl_};
  LightingWidget lt_widget_{ctl_};

  // Controls
  Gtk::Button btn_file_{"Import"};
  Gtk::MenuButton btn_primitive_;
  Gtk::MenuButton btn_objects_;
  Gtk::Box objects_list_{Gtk::Orientation::VERTICAL, 2};
  uint32_t last_primary_id_ = 0;

  Gtk::ToggleButton btn_reveal_sidebar_;

  // We save the Adjustments because
  // changes to Affine by GestureDrag are
  // reflected in the adjustments
  Glib::RefPtr<Gtk::Adjustment> obj_pitch_, obj_yaw_, obj_roll_, obj_X_, obj_Y_,
      obj_Z_, obj_scale_;

  // Misc members
  Gtk::MenuButton btn_capture_;
  Gtk::Button btn_screencast_{"Screencast (GIF 5s)"},
      btn_screenshot_{"Screenshot (JPEG / BMP)"},
      btn_screencast_preview_{"Preview of the model rotating (GIF 5s)"},

      btn_raytrace_{"Render the scene with ray tracing and save to BMP/PNG/JPEG"};
  Gtk::ProgressBar screencast_bar_, raytrace_bar_;
  List<Vector<uint8_t>> screencast_frames_;
  sigc::connection screencast_timer_{}, save_pulse_timer_{}, raytrace_timer_{};
  int screencast_frames_left_ = 0;
  std::jthread worker_, raytrace_worker_;
};

}  // namespace ec::view

#endif
