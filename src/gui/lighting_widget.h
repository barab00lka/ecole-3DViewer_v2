#ifndef GUI_LIGHTING_WIDGET_H_
#define GUI_LIGHTING_WIDGET_H_

#include <controller/scene_controller.h>
#include <gtkmm/adjustment.h>
#include <gtkmm/box.h>
#include <gtkmm/button.h>
#include <gtkmm/checkbutton.h>
#include <gtkmm/colordialogbutton.h>
#include <gtkmm/frame.h>
#include <gtkmm/notebook.h>

namespace ec::view {

class LightingWidget : public Gtk::Box {
 public:
  LightingWidget() = delete;
  LightingWidget(ec::ctl::SceneController& controller);
  ~LightingWidget() = default;

 private:
  // Per-tab widget handles, so we can refresh values without rebuilding.
  struct PointLightPage {
    Glib::RefPtr<Gtk::Adjustment> pos_x, pos_y, pos_z, intensity;
    Gtk::CheckButton* enabled = nullptr;
    Gtk::ColorDialogButton* color = nullptr;
  };

  // Construction
  void build_ambient_light();
  void build_point_lights();
  Gtk::Box* build_point_light_page(size_t index);
  void rebuild_point_light_pages();

  // Sync: single direction at a time, guarded by syncing_.
  void sync_from_controller();
  void refresh_point_light_pages();

  ec::ctl::SceneController& ctl_;

  // Ambient light
  Gtk::Frame* ambient_frame_ = nullptr;
  Glib::RefPtr<Gtk::Adjustment> ambient_intensity_;

  // Point lights
  Gtk::Notebook* notebook_ = nullptr;
  Gtk::Button add_btn_;
  Gtk::Button remove_btn_;
  Vector<PointLightPage> pages_;

  bool syncing_ = false;
};

}  // namespace ec::view

#endif
