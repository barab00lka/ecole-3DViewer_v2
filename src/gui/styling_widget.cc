#include <gtkmm/checkbutton.h>
#include <gtkmm/frame.h>
#include <gtkmm/object.h>
#include <gtkmm/popovermenu.h>
#include <gtkmm/scale.h>
#include <gtkmm/spinbutton.h>
#include <gtkmm/stringlist.h>
#include <gtkmm/window.h>
#include <gui/common.h>
#include <gui/defines.h>
#include <gui/styling_widget.h>

using ec::view::StylingWidget;

StylingWidget::StylingWidget(ec::ctl::SceneController& controller)
    : ctl_(controller) {
  // Helper: create a color row, wire its change signal to ctl_.SetColor,
  // and append it to 'parent'. Replaces the four hand-rolled copies below.
  // target_value is anything that casts to ColorTarget (kBgColor, kEdgeColor,
  // kObjectColor, ...), so call sites don't repeat the static_cast.
  auto add_color_row = [this](Gtk::Box& parent, const char* label,
                              auto target_value, bool with_alpha = false) {
    const auto target = static_cast<ColorTarget>(target_value);
    auto [row, btn] =
        createColorRow(label, to_gdk(ctl_.GetColor(target)), with_alpha);
    btn->property_rgba().signal_changed().connect([this, btn, target]() {
      auto c = btn->get_rgba();
      ctl_.SetColor(target, model::ColorRGBA{
                                static_cast<float>(c.get_red()),
                                static_cast<float>(c.get_green()),
                                static_cast<float>(c.get_blue()),
                                static_cast<float>(c.get_alpha()),
                            });
    });
    ctl_.on_scene_changed.push_back(
        [this, btn, target] { btn->set_rgba(to_gdk(ctl_.GetColor(target))); });
    parent.append(*row);
  };

  this->set_orientation(Gtk::Orientation::VERTICAL);
  this->set_margin(kWidgetMargin);
  this->set_spacing(kWidgetSpacing);
  this->set_hexpand(false);

  // Colors
  add_color_row(*this, "Background", ColorTarget::Background);

  // Floor display toggle
  {
    auto* button_floor = Gtk::make_managed<Gtk::CheckButton>("Display grid");
    button_floor->set_active(ctl_.IsPerspective());
    button_floor->signal_toggled().connect([this, button_floor]() {
      ctl_.SetFloorEnabled(button_floor->get_active());
    });
    this->append(*button_floor);
  }

  // Vertices styling
  auto* vt_frame = Gtk::make_managed<Gtk::Frame>("Vertices");
  vt_frame->set_label_align(Gtk::Align::CENTER);
  auto* vt_box =
      Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, kFieldSpacing);
  vt_frame->set_child(*vt_box);
  vt_box->set_margin(kFrameMargin);
  auto* vt_size_row =
      Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, kFieldSpacing);
  vt_size_row->set_halign(Gtk::Align::END);
  vt_size_row->append(*Gtk::make_managed<Gtk::Label>("Size"));

  vt_size_adj_ = Gtk::Adjustment::create(5.0, 1.0, 50.0, 1.0, 5.0, 0.0);
  vt_size_adj_->set_value(ctl_.GetVertexSize());
  auto* vt_size_spin = Gtk::make_managed<Gtk::SpinButton>(vt_size_adj_, 1.0, 0);
  vt_size_spin->set_numeric(true);
  vt_size_spin->set_wrap(false);
  vt_size_spin->set_width_chars(-1);
  vt_size_row->append(*vt_size_spin);

  vt_size_adj_->signal_value_changed().connect([this]() {
    ctl_.SetVertexSize(static_cast<float>(vt_size_adj_->get_value()));
  });

  vt_box->append(*vt_size_row);
  auto* vt_box_c =
      Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, kFieldSpacing);
  auto* vt_style_d = Gtk::make_managed<Gtk::DropDown>(
      Gtk::StringList::create({"None", "Circles", "Squares"}));
  vt_style_d->set_selected(static_cast<guint>(ctl_.GetVertexStyle()));
  vt_style_d->property_selected().signal_changed().connect(
      [this, vt_style_d]() {
        const guint idx = vt_style_d->get_selected();
        if (idx == GTK_INVALID_LIST_POSITION) return;
        ctl_.SetVertexStyle(static_cast<model::VertexStyle>(idx));
      });
  vt_box_c->append(*vt_style_d);
  add_color_row(*vt_box_c, "", ColorTarget::Vertex);
  vt_box->append(*vt_box_c);
  this->append(*vt_frame);

  // Texture load / unload
  btn_tex_load_.signal_clicked().connect(
      sigc::mem_fun(*this, &StylingWidget::onTextureBtnClicked));
  this->append(btn_tex_load_);

  // Save UV map (visible only when a model is loaded)
  btn_uv_save_.set_sensitive(false);
  btn_uv_save_.signal_clicked().connect(
      sigc::mem_fun(*this, &StylingWidget::onSaveUVMap));
  this->append(btn_uv_save_);

  // Edges
  auto* edge_frame = Gtk::make_managed<Gtk::Frame>("Edges");
  edge_frame->set_label_align(Gtk::Align::CENTER);
  auto* edge_box =
      Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, kFieldSpacing);
  edge_box->set_margin(kFrameMargin);
  edge_frame->set_child(*edge_box);
  auto* edge_width_row =
      Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, kFieldSpacing);
  edge_width_row->append(*Gtk::make_managed<Gtk::Label>("Width"));
  edge_width_row->set_halign(Gtk::Align::END);

  edge_width_adj_ = Gtk::Adjustment::create(1.0, 0.5, 20.0, 0.5, 2.0, 0.0);
  edge_width_adj_->set_value(ctl_.GetEdgeWidth());

  auto* edge_width_spin =
      Gtk::make_managed<Gtk::SpinButton>(edge_width_adj_, 0.5, 1);
  edge_width_spin->set_numeric(true);
  edge_width_spin->set_wrap(false);
  edge_width_spin->set_width_chars(-1);
  edge_width_row->append(*edge_width_spin);

  edge_width_adj_->signal_value_changed().connect([this]() {
    ctl_.SetLineSize(static_cast<float>(edge_width_adj_->get_value()));
  });

  edge_box->append(*edge_width_row);
  auto* edge_box_c =
      Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, kFieldSpacing);

  auto* edge_style_d = Gtk::make_managed<Gtk::DropDown>(
      Gtk::StringList::create({"Solid", "Dashed"}));
  edge_style_d->set_selected(static_cast<guint>(ctl_.GetEdgeStyle()));
  edge_style_d->property_selected().signal_changed().connect(
      [this, edge_style_d]() {
        const guint idx = edge_style_d->get_selected();
        if (idx == GTK_INVALID_LIST_POSITION) return;
        ctl_.SetEdgeStyle(static_cast<model::EdgeStyle>(idx));
      });
  edge_box_c->append(*edge_style_d);
  add_color_row(*edge_box_c, "", ColorTarget::Edge);
  edge_box->append(*edge_box_c);

  this->append(*edge_frame);

  // Shaded object styling (non-wireframe)
  auto* obj_box =
      Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, kFieldSpacing);

  // Object
  add_color_row(*obj_box, "Object color", ColorTarget::Base,
                /*with_alpha=*/true);
  // Helper creates a labelled Gtk::Scale row backed by an Adjustment and
  // appends it to 'parent'. If 'tooltip' is non-null, it's attached to the
  // row, label, and slider so hovering anywhere on it shows the hint.
  auto add_scale_row = [](Gtk::Box& parent, const char* label, double min,
                          double max, double step, double initial_value,
                          const char* tooltip = nullptr) {
    auto* row = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL,
                                            kFieldSpacing);
    auto* lbl = Gtk::make_managed<Gtk::Label>(label);
    lbl->set_xalign(0.0f);
    lbl->set_width_chars(14);
    row->append(*lbl);

    auto adj =
        Gtk::Adjustment::create(initial_value, min, max, step, step * 5.0, 0.0);
    auto* scale =
        Gtk::make_managed<Gtk::Scale>(adj, Gtk::Orientation::HORIZONTAL);
    scale->set_hexpand(true);
    scale->set_digits(2);
    scale->set_value_pos(Gtk::PositionType::RIGHT);
    row->append(*scale);

    if (tooltip) {
      row->set_tooltip_text(tooltip);
      lbl->set_tooltip_text(tooltip);
      scale->set_tooltip_text(tooltip);
    }

    parent.append(*row);
    return adj;
  };

  reflection_adj_ = add_scale_row(
      *obj_box, "Reflection", 0.0, 1.0, 0.01, ctl_.GetReflection(),
      "Applies only to the ray-traced render (RenderRayTraced)");
  reflection_adj_->signal_value_changed().connect([this]() {
    ctl_.SetReflection(static_cast<float>(reflection_adj_->get_value()));
  });

  roughness_adj_ =
      add_scale_row(*obj_box, "Roughness", 0.0, 1.0, 0.01, ctl_.GetRoughness());
  roughness_adj_->signal_value_changed().connect([this]() {
    ctl_.SetRoughness(static_cast<float>(roughness_adj_->get_value()));
  });

  ior_adj_ = add_scale_row(
      *obj_box, "Refractive index", 1.0, 3.0, 0.01, ctl_.GetRefractiveIndex(),
      "Applies only to the ray-traced render (RenderRayTraced)");
  ior_adj_->signal_value_changed().connect([this]() {
    ctl_.SetRefractiveIndex(static_cast<float>(ior_adj_->get_value()));
  });

  this->append(*obj_box);

  // Type of object display
  auto* frame = Gtk::make_managed<Gtk::Frame>("Object display mode");
  frame->set_label_align(Gtk::Align::CENTER);
  auto* box =
      Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, kFieldSpacing);
  box->set_margin(kFrameMargin);
  auto rb1 = Gtk::make_managed<Gtk::CheckButton>("Wireframe mode"),
       rb2 = Gtk::make_managed<Gtk::CheckButton>("Flat shading"),
       rb3 = Gtk::make_managed<Gtk::CheckButton>("Smooth shading");
  rb1->signal_toggled().connect([this, rb1, edge_frame, obj_box]() {
    if (rb1->get_active()) ctl_.SetDisplayType(model::ShadingStyle::None);
    edge_frame->set_visible();
    obj_box->set_visible(false);
    btn_tex_load_.set_visible(false);
    btn_uv_save_.set_visible(false);
  });
  rb2->signal_toggled().connect([this, rb2, edge_frame, obj_box]() {
    if (rb2->get_active()) ctl_.SetDisplayType(model::ShadingStyle::Flat);
    obj_box->set_visible();
    btn_tex_load_.set_visible();
    btn_uv_save_.set_visible();
    edge_frame->set_visible(false);
  });
  rb3->signal_toggled().connect([this, rb3, edge_frame, obj_box]() {
    if (rb3->get_active()) ctl_.SetDisplayType(model::ShadingStyle::Smooth);
    obj_box->set_visible();
    btn_tex_load_.set_visible();
    btn_uv_save_.set_visible();
    edge_frame->set_visible(false);
  });

  rb2->set_group(*rb1), rb3->set_group(*rb1);
  box->append(*rb1), box->append(*rb2), box->append(*rb3);
  frame->set_child(*box);

  this->append(*frame);
  this->reorder_child_at_start(*frame);

  // Set up callbacks for controller notifications
  ctl_.on_texture_changed.push_back(
      [this](const model::Texture* const texture, uint32_t id) {
        (void)id;  // stub as not needed here for now
        if (texture == nullptr) {
          btn_tex_load_.set_label("Apply texture");
          btn_uv_save_.set_sensitive(false);
        } else {
          btn_tex_load_.set_label("Unload texture");
          btn_uv_save_.set_sensitive();
        }
      });

  // when gui chooses another object, this gets called
  // so we update GUI here so that
  // it displays actual info about the current object
  ctl_.on_scene_changed.push_back([this, edge_style_d, edge_w = edge_width_adj_,
                                   vt_sz = vt_size_adj_, vt_style_d, rb1, rb2,
                                   rb3] {
    switch (ctl_.GetDisplayType()) {
      case model::ShadingStyle::None:
        rb1->set_active();
        break;
      case model::ShadingStyle::Flat:
        rb2->set_active();
        break;
      case model::ShadingStyle::Smooth:
        rb3->set_active();
        break;
    }

    vt_style_d->set_selected(static_cast<guint>(ctl_.GetVertexStyle()));
    vt_sz->set_value(ctl_.GetVertexSize());
    edge_w->set_value(ctl_.GetEdgeWidth());
    edge_style_d->set_selected(static_cast<guint>(ctl_.GetEdgeStyle()));
    reflection_adj_->set_value(ctl_.GetReflection());
    roughness_adj_->set_value(ctl_.GetRoughness());
    ior_adj_->set_value(ctl_.GetRefractiveIndex());

    if (!ctl_.IsLoadedTexture()) {
      btn_tex_load_.set_label("Apply texture");
      btn_uv_save_.set_sensitive(false);
    } else {
      btn_tex_load_.set_label("Unload texture");
      btn_uv_save_.set_sensitive();
    }
  });
}

void StylingWidget::onTextureBtnClicked() {
  if (ctl_.IsLoadedTexture()) {
    ctl_.LoadTexture("");
    btn_uv_save_.set_sensitive(false);
    return;
  }

  auto* parent = dynamic_cast<Gtk::Window*>(get_root());
  if (!parent) return;

  open_file_dialog(
      *parent, "Load texture image (max 1024x1024)",
      {{"Images", "*.bmp"}, {"Images", "*.png"}, {"Images", "*.jpg"}},
      [this](std::string path) { onTexturePathChosen(std::move(path)); });
}

void StylingWidget::onTexturePathChosen(std::string path) {
  if (path.empty()) {
    LOG_WARN("GUI", "No texture selected.");
    return;
  }
  try {
    ctl_.LoadTexture(path);
  } catch (const std::exception& e) {
    LOG_WARN("GUI", e.what());
  }
}

void StylingWidget::onSaveUVMap() {
  if (!ctl_.HasSelection()) {
    LOG_WARN("GUI", "Unable to save UV map: No model selected.");
    return;
  }
  if (!ctl_.IsLoadedTexture()) {
    LOG_WARN("GUI", "Unable to save UV map: No texture loaded.");
    return;
  }

  auto* parent = dynamic_cast<Gtk::Window*>(get_root());
  if (!parent) return;

  save_file_dialog(
      *parent, "Save UV map", "uv_map.bmp", {{"BMP image", "*.bmp"}},
      [this](std::string path) { onUVMapPathChosen(std::move(path)); });
}

void StylingWidget::onUVMapPathChosen(std::string path) {
  if (path.empty()) {
    LOG_INFO("GUI", "Saving UV map failed: no path given");
    return;
  }
  if (!has_ext(path, ".bmp") && !has_ext(path, ".BMP")) {
    path += ".bmp";
  }
  auto out = ctl_.SaveUVMap();
  if (!out) {
    LOG_WARN("GUI", "Unable to Save UV map");
  } else {
    try {
      const std::string final_path =
          save_rgba_image(path, ".bmp", out->rgba.data(), out->w, out->h,
                          /*flip_vertically=*/false,
                          /*has_alpha=*/false);
      LOG_WARN("GUI", "Saved to: " + final_path);
    } catch (const std::exception& e) {
      LOG_ERR("GUI", std::string("Save failed: ") + e.what());
    }
  }
}
