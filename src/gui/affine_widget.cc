#include <gtkmm/checkbutton.h>
#include <gtkmm/eventcontrollerscroll.h>
#include <gtkmm/frame.h>
#include <gtkmm/gesturedrag.h>
#include <gtkmm/gesturezoom.h>
#include <gtkmm/spinbutton.h>
#include <gui/defines.h>
#include <gui/main_window.h>

#include <cmath>
namespace ec::view {
using std::fmod;

// TODO: barab00lka - make it separate widget with this as constructor
Gtk::Box* MainWindow::createAffineControls() {
  auto* ctls = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL);
  ctls->set_margin(kWidgetMargin);
  ctls->set_spacing(kWidgetSpacing);

  // Projection toggle
  {
    auto* button_projection =
        Gtk::make_managed<Gtk::CheckButton>("Perspective");
    button_projection->set_active(ctl_.IsPerspective());
    button_projection->signal_toggled().connect([this, button_projection]() {
      ctl_.SetPerspective(button_projection->get_active());
    });
    ctls->append(*button_projection);
  }

  // Reset affine transformations button
  {
    auto* btn_reset = Gtk::make_managed<Gtk::Button>("Reset");
    btn_reset->set_tooltip_text(
        "Reset affine transformations to initial parameters");
    btn_reset->signal_clicked().connect([this]() { ctl_.ResetAffine(); });
    ctls->append(*btn_reset);
  }

  // Rotate
  {
    auto* rot_frame = Gtk::make_managed<Gtk::Frame>("Rotate");
    rot_frame->set_label_align(Gtk::Align::CENTER);
    auto* rot_box =
        Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, kFieldSpacing);
    rot_box->set_margin(kFrameMargin);
    rot_frame->set_child(*rot_box);
    rot_box->append(*createAxisSliderBox(kAxis::X, obj_pitch_));
    rot_box->append(*createAxisSliderBox(kAxis::Y, obj_yaw_));
    rot_box->append(*createAxisSliderBox(kAxis::Z, obj_roll_));
    ctls->append(*rot_frame);
  }

  // Scale
  {
    auto* box = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL);
    box->append(*Gtk::make_managed<Gtk::Label>("Scale "));
    box->set_spacing(kFieldSpacing);
    box->set_halign(Gtk::Align::END);

    obj_scale_ = Gtk::Adjustment::create(
        ctl::SceneController::kScaleBase, ctl::SceneController::kScaleMin,
        ctl::SceneController::kScaleMax, 0.1, 1.0);
    obj_scale_->signal_value_changed().connect(sigc::bind(
        sigc::mem_fun(*this, &MainWindow::onScaleChange), obj_scale_));

    auto* spin = Gtk::make_managed<Gtk::SpinButton>(obj_scale_, 0.1, 3);
    spin->set_numeric(true);
    spin->set_wrap(false);
    spin->set_width_chars(-1);
    box->append(*spin);
    ctls->append(*box);
  }

  // Move object
  auto* mv_frame = Gtk::make_managed<Gtk::Frame>("Move");
  mv_frame->set_label_align(Gtk::Align::CENTER);
  auto* mv_box =
      Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, kFieldSpacing);
  mv_box->set_margin(kFrameMargin);
  mv_frame->set_child(*mv_box);
  mv_box->append(*createMovementField(kAxis::X, obj_X_));
  mv_box->append(*createMovementField(kAxis::Y, obj_Y_));
  mv_box->append(*createMovementField(kAxis::Z, obj_Z_));
  ctls->append(*mv_frame);

  return ctls;
}

void MainWindow::sync_affine_params() {
  using ctl::Axis;
  auto wrap360 = [](double d) {
    d = fmod(d, 360.0);
    return d < 0.0 ? d + 360.0 : d;
  };
  if (obj_pitch_) obj_pitch_->set_value(wrap360(ctl_.GetRotationDeg(Axis::X)));
  if (obj_yaw_) obj_yaw_->set_value(wrap360(ctl_.GetRotationDeg(Axis::Y)));
  if (obj_roll_) obj_roll_->set_value(wrap360(ctl_.GetRotationDeg(Axis::Z)));
  if (obj_scale_) obj_scale_->set_value(ctl_.GetScale());

  model::Vec3D obj_pos = ctl_.GetObjPos();
  if (obj_X_) obj_X_->set_value(obj_pos.x);
  if (obj_Y_) obj_Y_->set_value(obj_pos.y);
  if (obj_Z_) obj_Z_->set_value(obj_pos.z);
}

void MainWindow::setup_gesture_controls() {
  setup_pinch_zoom();
  setup_scroll_controls();
  setup_gesture_drag();
}

void MainWindow::setup_pinch_zoom() {
  // GestureZoom reports a cumulative scale from begin(), so remember the
  // camera distance at begin() and divide by the scale.
  auto base = std::make_shared<float>(ctl_.GetCamDistance());
  auto pinch = Gtk::GestureZoom::create();
  pinch->signal_begin().connect(
      [this, base](Gdk::EventSequence*) { *base = ctl_.GetCamDistance(); });
  pinch->signal_scale_changed().connect([this, base](double scale) {
    ctl_.SetCamDistance(*base / static_cast<float>(scale));
  });
  gl_canvas_.add_controller(pinch);
}

void MainWindow::setup_scroll_controls() {
  auto scroll = Gtk::EventControllerScroll::create();
  scroll->set_flags(Gtk::EventControllerScroll::Flags::BOTH_AXES);
  scroll->signal_scroll().connect(
      [this, scroll](double dx, double dy) -> bool {
        const auto mods = scroll->get_current_event_state();
        const bool ctrl =
            (mods & Gdk::ModifierType::CONTROL_MASK) != Gdk::ModifierType{};
        const bool shift =
            (mods & Gdk::ModifierType::SHIFT_MASK) != Gdk::ModifierType{};

        if (ctrl) {
          ctl_.ApplyZoom(-dy);
        } else if (shift) {
          ctl_.PanCamera(static_cast<float>(dx * kPanFactor),
                         static_cast<float>(-dy * kPanFactor));
        } else {
          ctl_.OrbitCamera(static_cast<float>(-dy * kRotFactor),
                           static_cast<float>(dx * kRotFactor));
        }
        return true;
      },
      false);
  gl_canvas_.add_controller(scroll);
}

void MainWindow::setup_gesture_drag() {
  struct Offset {
    double x = 0.0, y = 0.0;
  };
  auto prev = std::make_shared<Offset>();

  auto drag = Gtk::GestureDrag::create();
  drag->set_button(GDK_BUTTON_MIDDLE);
  gl_canvas_.add_controller(drag);

  drag->signal_drag_begin().connect(
      [prev](double, double) { *prev = Offset{}; });

  drag->signal_drag_update().connect([this, drag, prev](double ox, double oy) {
    const double dx = ox - prev->x;
    const double dy = oy - prev->y;
    *prev = {ox, oy};

    // Re-check Shift on every frame so mid-drag press/release is honoured.
    const auto mods = drag->get_current_event_state();
    const bool shift =
        (mods & Gdk::ModifierType::SHIFT_MASK) != Gdk::ModifierType{};

    if (shift) {
      // Pan — same signs as the scroll-wheel Shift branch, so the two agree.
      ctl_.PanCamera(static_cast<float>(-dx * kPanFactor),
                     static_cast<float>(dy * kPanFactor));
    } else {
      // Orbit — your existing convention.
      ctl_.OrbitCamera(static_cast<float>(dy * kRotFactor),
                       static_cast<float>(-dx * kRotFactor));
    }
  });
}

Gtk::Box* MainWindow::createAxisSliderBox(
    kAxis axis, Glib::RefPtr<Gtk::Adjustment>& p_adj) {
  auto* box = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 4);
  const char* text = axis == kAxis::X   ? "Pitch "
                     : axis == kAxis::Y ? "Yaw "
                                        : "Roll ";

  auto* label = Gtk::make_managed<Gtk::Label>(text, Gtk::Align::CENTER);
  label->set_hexpand(true);
  box->append(*label);

  p_adj = Gtk::Adjustment::create(0.0, 0.0, 359.0, 1.0, 12.0, 0.0);

  p_adj->signal_value_changed().connect(sigc::bind(
      sigc::mem_fun(*this, &MainWindow::onRotateAround), axis, p_adj));

  auto* spin = Gtk::make_managed<Gtk::SpinButton>(p_adj, 1.0, 0);
  spin->set_numeric(true);
  spin->set_wrap(true);
  spin->set_range(p_adj->get_lower() - 1, p_adj->get_upper() + 1);
  spin->set_width_chars(-1);
  box->append(*spin);
  return box;
}
Gtk::Box* MainWindow::createMovementField(kAxis axis,
                                          Glib::RefPtr<Gtk::Adjustment>& p_adj,
                                          const float initial) {
  auto* box = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 4);
  const char* text = axis == kAxis::X   ? "X axis "
                     : axis == kAxis::Y ? "Y axis "
                                        : "Z axis ";

  auto* label = Gtk::make_managed<Gtk::Label>(text, Gtk::Align::CENTER);
  label->set_hexpand(false);
  box->append(*label);

  p_adj = Gtk::Adjustment::create(initial, ctl::SceneController::kOffsetMin,
                                  ctl::SceneController::kOffsetMax, 0.5, 1.0);
  p_adj->signal_value_changed().connect([this, p_adj, axis]() {
    const float v = static_cast<float>(p_adj->get_value());
    ctl_.SetOffset(static_cast<ctl::Axis>(axis), v);
  });

  auto* spin = Gtk::make_managed<Gtk::SpinButton>(p_adj, 0.5, 1);
  spin->set_numeric(true);
  spin->set_wrap(true);
  spin->set_width_chars(-1);
  box->append(*spin);

  return box;
}

}  // namespace ec::view
