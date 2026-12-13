#include <gtkmm/image.h>
#include <gtkmm/label.h>
#include <gtkmm/spinbutton.h>
#include <gui/common.h>
#include <gui/defines.h>
#include <gui/lighting_widget.h>

#include <string>
#include <utility>

namespace ec::view {

namespace {

// Appends a "label + spin button" row to `parent`. The label column has
// a fixed width so rows align. Returns the adjustment so the caller can
// wire value_changed to a controller setter.
Glib::RefPtr<Gtk::Adjustment> add_spin_row(Gtk::Box& parent,
                                           const std::string& label, double min,
                                           double max, double step,
                                           double initial) {
  auto* row =
      Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, kFieldSpacing);
  auto* lbl = Gtk::make_managed<Gtk::Label>(label);
  lbl->set_width_chars(8);
  row->append(*lbl);

  auto adj = Gtk::Adjustment::create(initial, min, max, step, step * 5.0, 0.0);
  auto* spin = Gtk::make_managed<Gtk::SpinButton>(adj, step, 1);
  spin->set_numeric(true);
  spin->set_width_chars(6);
  spin->set_halign(Gtk::Align::END);
  row->append(*spin);
  parent.append(*row);
  return adj;
}

}  // namespace

LightingWidget::LightingWidget(ec::ctl::SceneController& controller)
    : ctl_(controller) {
  set_orientation(Gtk::Orientation::VERTICAL);
  set_margin(kWidgetMargin);
  set_spacing(kWidgetSpacing);
  set_hexpand(false);
  set_halign(Gtk::Align::START);

  build_ambient_light();
  build_point_lights();

  ctl_.on_scene_changed.push_back([this] { sync_from_controller(); });
}

// ─── Ambient light ────────────────────────────────────────────────────
void LightingWidget::build_ambient_light() {
  ambient_frame_ = Gtk::make_managed<Gtk::Frame>("Ambient Light");
  ambient_frame_->set_label_align(Gtk::Align::CENTER);
  ambient_frame_->set_halign(Gtk::Align::CENTER);
  auto* box =
      Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, kFieldSpacing);
  box->set_margin(kFrameMargin);
  ambient_frame_->set_child(*box);

  ambient_intensity_ = add_spin_row(*box, "Intensity", 0.0, 10.0, 0.1,
                                    ctl_.GetAmbientIntensity());
  ambient_intensity_->signal_value_changed().connect([this] {
    if (syncing_) return;
    syncing_ = true;
    ctl_.SetAmbientIntensity(
        static_cast<float>(ambient_intensity_->get_value()));
    syncing_ = false;
  });

  auto [row, btn] =
      createColorRow("Color", to_gdk(ctl_.GetColor(ColorTarget::Ambient)),
                     /*with_alpha=*/false);
  btn->property_rgba().signal_changed().connect([this, btn] {
    if (syncing_) return;
    syncing_ = true;
    const auto c = btn->get_rgba();
    ctl_.SetColor(ColorTarget::Ambient, {
                                            static_cast<float>(c.get_red()),
                                            static_cast<float>(c.get_green()),
                                            static_cast<float>(c.get_blue()),
                                            static_cast<float>(c.get_alpha()),
                                        });
    syncing_ = false;
  });
  box->append(*row);

  append(*ambient_frame_);
}

// ─── Point lights ─────────────────────────────────────────────────────
void LightingWidget::build_point_lights() {
  auto* frame = Gtk::make_managed<Gtk::Frame>("Point Lights");
  frame->set_label_align(Gtk::Align::CENTER);
  frame->set_halign(Gtk::Align::START);
  auto* outer =
      Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, kFieldSpacing);
  outer->set_margin(kFrameMargin);
  frame->set_child(*outer);

  auto* row =
      Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, kFieldSpacing);

  notebook_ = Gtk::make_managed<Gtk::Notebook>();
  notebook_->set_scrollable(true);
  row->append(*notebook_);

  auto* btn_col =
      Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, kFieldSpacing);
  btn_col->set_valign(Gtk::Align::START);

  {
    auto* icon = Gtk::make_managed<Gtk::Image>();
    icon->set_from_icon_name("list-add-symbolic");
    icon->set_pixel_size(12);
    add_btn_.set_child(*icon);
    add_btn_.set_tooltip_text("Add point light");
    add_btn_.add_css_class("flat");
  }
  {
    auto* icon = Gtk::make_managed<Gtk::Image>();
    icon->set_from_icon_name("list-remove-symbolic");
    icon->set_pixel_size(12);
    remove_btn_.set_child(*icon);
    remove_btn_.set_tooltip_text("Remove current point light");
    remove_btn_.add_css_class("flat");
  }
  btn_col->append(add_btn_);
  btn_col->append(remove_btn_);
  row->append(*btn_col);

  outer->append(*row);
  append(*frame);

  add_btn_.signal_clicked().connect([this] {
    syncing_ = true;
    ctl_.AddPointLight({});
    syncing_ = false;
    rebuild_point_light_pages();
    notebook_->set_current_page(
        static_cast<int>(ctl_.GetPointLightCount() - 1));
  });

  remove_btn_.signal_clicked().connect([this] {
    const int current = notebook_->get_current_page();
    if (current < 0) return;
    if (ctl_.GetPointLightCount() <= 1) return;
    syncing_ = true;
    ctl_.RemovePointLight(static_cast<size_t>(current));
    syncing_ = false;
    rebuild_point_light_pages();
    notebook_->set_current_page(0);
  });

  rebuild_point_light_pages();
}

Gtk::Box* LightingWidget::build_point_light_page(size_t index) {
  auto* page =
      Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, kFieldSpacing);
  page->set_margin(kFrameMargin);

  const auto light = ctl_.GetPointLight(index);
  PointLightPage pw;

  // Enabled
  auto* enabled = Gtk::make_managed<Gtk::CheckButton>("Enabled");
  enabled->set_active(light.enabled);
  enabled->signal_toggled().connect([this, index, enabled] {
    if (syncing_) return;
    syncing_ = true;
    ctl_.SetPointLightEnabled(index, enabled->get_active());
    syncing_ = false;
  });
  page->append(*enabled);
  pw.enabled = enabled;

  // Position X / Y / Z
  const std::string labels[] = {"Pos X", "Pos Y", "Pos Z"};
  const float initial[] = {light.pos.x, light.pos.y, light.pos.z};
  const ctl::Axis axes[] = {ctl::Axis::X, ctl::Axis::Y, ctl::Axis::Z};
  Glib::RefPtr<Gtk::Adjustment>* slots[] = {&pw.pos_x, &pw.pos_y, &pw.pos_z};

  for (int i = 0; i < 3; ++i) {
    auto adj = add_spin_row(*page, labels[i], -100.0, 100.0, 0.5, initial[i]);
    adj->signal_value_changed().connect([this, index, axis = axes[i], adj] {
      if (syncing_) return;
      syncing_ = true;
      ctl_.SetPointLightPos(index, axis, static_cast<float>(adj->get_value()));
      syncing_ = false;
    });
    *slots[i] = adj;
  }

  // Intensity
  pw.intensity =
      add_spin_row(*page, "Intensity", 0.0, 10.0, 0.1, light.intensity);
  pw.intensity->signal_value_changed().connect([this, index,
                                                adj = pw.intensity] {
    if (syncing_) return;
    syncing_ = true;
    ctl_.SetPointLightIntensity(index, static_cast<float>(adj->get_value()));
    syncing_ = false;
  });

  // Color
  auto [row, btn] = createColorRow("Color", to_gdk(light.col), true);
  btn->property_rgba().signal_changed().connect([this, index, btn] {
    if (syncing_) return;
    syncing_ = true;
    const auto c = btn->get_rgba();
    ctl_.SetPointLightColor(index, {
                                       static_cast<float>(c.get_red()),
                                       static_cast<float>(c.get_green()),
                                       static_cast<float>(c.get_blue()),
                                       static_cast<float>(c.get_alpha()),
                                   });
    syncing_ = false;
  });
  page->append(*row);
  pw.color = btn;

  pages_.push_back(std::move(pw));
  return page;
}

void LightingWidget::rebuild_point_light_pages() {
  if (!notebook_) return;

  const int saved = notebook_->get_current_page();
  pages_.clear();
  while (notebook_->get_n_pages() > 0) notebook_->remove_page(0);

  const size_t count = ctl_.GetPointLightCount();
  for (size_t i = 0; i < count; ++i) {
    const std::string name = (i == 0) ? "Main" : "P" + std::to_string(i);
    notebook_->append_page(*build_point_light_page(i), name);
  }

  if (saved >= 0 && saved < static_cast<int>(count)) {
    notebook_->set_current_page(saved);
  } else if (count > 0) {
    notebook_->set_current_page(0);
  }
}

void LightingWidget::refresh_point_light_pages() {
  if (pages_.size() != ctl_.GetPointLightCount()) return;

  for (size_t i = 0; i < pages_.size(); ++i) {
    const auto light = ctl_.GetPointLight(i);
    auto& w = pages_[i];
    if (w.pos_x) w.pos_x->set_value(light.pos.x);
    if (w.pos_y) w.pos_y->set_value(light.pos.y);
    if (w.pos_z) w.pos_z->set_value(light.pos.z);
    if (w.intensity) w.intensity->set_value(light.intensity);
    if (w.enabled) w.enabled->set_active(light.enabled);
    if (w.color) w.color->set_rgba(to_gdk(light.col));
  }
}

// Single entry point for "controller state changed" -> "widget should
// reflect it". Rebuild vs. refresh is decided by the light count.
void LightingWidget::sync_from_controller() {
  const bool wireframe = ctl_.GetDisplayType() == model::ShadingStyle::None;
  if (ambient_frame_) ambient_frame_->set_visible(!wireframe);

  if (syncing_) return;
  syncing_ = true;

  if (ambient_intensity_) {
    ambient_intensity_->set_value(ctl_.GetAmbientIntensity());
  }

  if (notebook_) {
    const size_t new_count = ctl_.GetPointLightCount();
    if (new_count != static_cast<size_t>(notebook_->get_n_pages())) {
      rebuild_point_light_pages();
    } else {
      refresh_point_light_pages();
    }
  }

  syncing_ = false;
}

}  // namespace ec::view
