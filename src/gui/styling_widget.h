#ifndef GUI_STYLING_WIDGET_H_
#define GUI_STYLING_WIDGET_H_
#include <controller/scene_controller.h>
#include <gtkmm/adjustment.h>
#include <gtkmm/box.h>
#include <gtkmm/button.h>
#include <gtkmm/checkbutton.h>
#include <gtkmm/dropdown.h>
#include <gtkmm/frame.h>
#include <gtkmm/label.h>
#include <gtkmm/scale.h>
#include <gtkmm/stringlist.h>

namespace ec::view {
class StylingWidget : public Gtk::Box {
 public:
  StylingWidget() = delete;
  StylingWidget(ec::ctl::SceneController& controller);
  ~StylingWidget() = default;

 private:
  void onTextureBtnClicked();
  void onSaveUVMap();
  void onTexturePathChosen(std::string path);
  void onUVMapPathChosen(std::string path);
  void buildPointLightControls(Gtk::Box* parent);
  void refreshPointLightControls();
  void refreshPointLightDropdown();

  ec::ctl::SceneController& ctl_;

  Glib::RefPtr<Gtk::Adjustment> vt_size_adj_, edge_width_adj_;
  Glib::RefPtr<Gtk::Adjustment> reflection_adj_, roughness_adj_, ior_adj_;
  Gtk::Button btn_tex_load_{"Apply texture"}, btn_uv_save_{"Save UV map"};
};
}  // namespace ec::view
#endif
