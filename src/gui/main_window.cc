#include <giomm/liststore.h>
#include <glibmm/main.h>
#include <glibmm/miscutils.h>
#include <glibmm/timer.h>
#include <gtkmm/alertdialog.h>
#include <gtkmm/checkbutton.h>
#include <gtkmm/colordialog.h>
#include <gtkmm/colordialogbutton.h>
#include <gtkmm/dialog.h>
#include <gtkmm/dropdown.h>
#include <gtkmm/error.h>
#include <gtkmm/image.h>
#include <gtkmm/scrolledwindow.h>
#include <gtkmm/separator.h>
#include <gtkmm/spinbutton.h>
#include <gtkmm/stringlist.h>
#include <gui/common.h>
#include <gui/gif_writer.h>
#include <gui/main_window.h>

#include <cassert>
#include <functional>
#include <iostream>
#include <memory>
#include <thread>

using ec::view::MainWindow;

MainWindow::MainWindow(int argc, char* argv[])
    : ctl_(config_path_from_args(argc, argv)) {
  maximize();  // requests to maximize window from the OS by default
  auto* vBox_main_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL);
  vBox_main_->set_margin(8);
  vBox_main_->set_spacing(6);
  set_child(*vBox_main_);

  // Wire callbacks FIRST
  {
    ctl_.on_scene_changed.push_back([this] {
      overlay_.set_text_color(
          negative(to_gdk(ctl_.GetColor(ColorTarget::Background))));
      gl_canvas_.queue_render();
      // LOG_INFO("GUI", "on_scene_changed called");
    });
    ctl_.on_transform_changed.push_back([this] {
      // LOG_INFO("GUI", "on_transform_changed called");
      sync_affine_params();  // TODO: barab00lka - move this to separate
                             // affine_widget calback

      const uint32_t pid = ctl_.PrimaryId();
      if (pid != last_primary_id_) {
        last_primary_id_ = pid;
        update_hud();
      }
    });
    ctl_.on_model_imported.push_back([this](const model::Mesh& m, uint32_t id) {
      // LOG_INFO("GUI", "on_model_imported called");
      gl_canvas_.NewMesh(m, id);
      gl_canvas_.SetScene(ctl_.scene());
      sync_affine_params();  // TODO: barab00lka - move this to separate
                             // affine_widget calback

      btn_capture_.set_visible(true);
      btn_raytrace_.set_visible(true);
      btn_objects_.set_visible(true);
      btn_raytrace_.set_visible(true);
    });
    ctl_.on_object_removed.push_back([this](uint32_t id) {
      // LOG_INFO("GUI", "on_object_removed called");
      gl_canvas_.RemoveObject(id);
      if (btn_objects_.get_active()) refresh_objects_list();
      sync_affine_params();  // TODO: barab00lka - move this to separate
                             // affine_widget calback
      if (ctl_.ObjectCount() == 0) {
        btn_capture_.set_visible(false);
        btn_objects_.set_visible(false);
        btn_raytrace_.set_visible(false);
      }
    });
    ctl_.on_texture_changed.push_back(
        [this](const model::Texture* const texture, uint32_t id) {
          // LOG_INFO("GUI", "on_texture_changed called");
          gl_canvas_.UploadTextureForObject(id, texture);
        });
    gl_canvas_.on_resized = [this](int w, int h) {
      // LOG_INFO("GUI", "on_resized called");
      ctl_.SetViewport(static_cast<float>(w), static_cast<float>(h));
      gl_canvas_.queue_render();
    };
  }

  // Here we initialize state from the save
  ctl_.LoadSettings();

  // Settings auto save on close
  signal_close_request().connect(
      [this]() -> bool {
        ctl_.SaveSettings();
        return false;
      },
      false);
  // Settings auto save every 5 seconds for config persistence
  auto autosave_timer_ = std::make_unique<sigc::connection>();
  *autosave_timer_ = Glib::signal_timeout().connect(
      sigc::bind(sigc::mem_fun(*this, &MainWindow::on_autosave_timeout)),
      kAutoSaveIntervalMs);

  // Setup header bar
  auto bar = Gtk::make_managed<Gtk::HeaderBar>();
  {
    bar->set_title_widget(*Gtk::make_managed<Gtk::Label>("3DViewer"));
    set_titlebar(*bar);

    // Open file
    {
      btn_file_.set_tooltip_text("Import a model from a file");
      btn_file_.signal_clicked().connect(
          sigc::mem_fun(*this, &MainWindow::onImportClicked));
      bar->pack_start(btn_file_);
    }

    // Add analytic primitive (standard pool)
    {
      btn_primitive_.set_label("Add primitive");
      btn_primitive_.set_popover(*createPrimitiveMenu());
      btn_primitive_.set_tooltip_text(
          "Add an analytic primitive: sphere, cylinder, cone, cube, pyramid");
      bar->pack_start(btn_primitive_);
    }

    // Setup screencasting menu
    {
      bar->pack_start(btn_capture_);
      btn_capture_.set_popover(*createScreencastMenu());
      btn_capture_.set_label("Save");
      btn_capture_.set_visible(false);  // becomes visible when model loaded
      btn_capture_.set_icon_name("camera-photo-symbolic");
      btn_capture_.set_tooltip_text("Capture screenshot or screencast");
      // Recording progress bar
      bar->pack_start(screencast_bar_);
      screencast_bar_.set_show_text(true);
      screencast_bar_.set_visible(false);
      screencast_bar_.set_margin(6);
    }

    // Setup Ray-tracing render controls
    {
      btn_raytrace_.set_tooltip_text(
          "Render the scene with ray tracing and save to BMP/PNG/JPEG");
      btn_raytrace_.signal_clicked().connect(
          sigc::mem_fun(*this, &MainWindow::onRaytraceClicked));
      btn_raytrace_.set_visible(false);  // becomes visible when model loaded
      bar->pack_start(btn_raytrace_);
      // Render progress bar
      bar->pack_start(raytrace_bar_);
      raytrace_bar_.set_show_text(true);
      raytrace_bar_.set_visible(false);
      raytrace_bar_.set_show_text(true);
    }

    // Side controls Stack reveal button
    bar->pack_end(btn_reveal_sidebar_);

    // Objects panel (right side of the header bar)
    {
      btn_objects_.set_icon_name("view-list-symbolic");
      btn_objects_.set_label("Objects");
      btn_objects_.set_tooltip_text("Select objects to transform / remove");
      btn_objects_.set_popover(*createObjectsPopover());
      btn_objects_.set_visible(false);  // appears on first model load
      btn_objects_.property_active().signal_changed().connect([this]() {
        if (btn_objects_.get_active()) refresh_objects_list();
      });
      bar->pack_end(btn_objects_);
    }
  }

  // setup HUD and GLArea
  {
    setup_gesture_controls();  // sets up gesture controls in GLAreaWidget
    overlay_.set_expand();
    add_controller(
        overlay_.get_controller());  // GLAreaWidget is overlay_'s controller
    vBox_main_->append(overlay_);
  }

  // Sidebar: Stack(Styling | Affine | Lighting) + StackSwitcher, one Revealer
  {
    auto* side = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 6);
    side->set_hexpand(false);
    side->set_halign(Gtk::Align::START);

    auto* stack = Gtk::make_managed<Gtk::Stack>();
    stack->set_transition_type(Gtk::StackTransitionType::SLIDE_LEFT_RIGHT);
    stack->set_transition_duration(150);

    auto page_styling = stack->add(st_widget_, "styling", "Styling");
    page_styling->set_icon_name("applications-graphics-symbolic");

    auto page_affine = stack->add(*createAffineControls(), "affine", "Affine");
    page_affine->set_icon_name("object-rotate-left-symbolic");

    auto page_lighting = stack->add(lt_widget_, "lighting", "Lighting");
    page_lighting->set_icon_name("display-brightness-symbolic");

    stack->set_visible_child("styling");
    stack->set_hexpand(false);
    stack->set_halign(Gtk::Align::START);

    auto* switcher = Gtk::make_managed<Gtk::StackSwitcher>();
    switcher->set_stack(*stack);

    side->append(*switcher);
    side->append(*stack);

    auto* rv = Gtk::make_managed<Gtk::Revealer>();
    rv->set_transition_type(Gtk::RevealerTransitionType::SLIDE_RIGHT);
    rv->set_transition_duration(200);
    rv->set_reveal_child(true);
    rv->set_child(*side);
    rv->set_hexpand(false);

    auto* icon = Gtk::make_managed<Gtk::Image>();
    icon->set_from_icon_name("applications-system-symbolic");
    icon->set_pixel_size(16);
    btn_reveal_sidebar_.set_child(*icon);
    btn_reveal_sidebar_.set_tooltip_text("Styling / affine controls");
    btn_reveal_sidebar_.set_active(true);
    btn_reveal_sidebar_.signal_toggled().connect([this, rv]() {
      rv->set_reveal_child(btn_reveal_sidebar_.get_active());
    });

    vBox_main_->append(*rv);
  }

  // This is one-shot — signal_realize fires once when the window shows.
  gl_canvas_.signal_realize().connect([this]() {
    gl_canvas_.SetScene(ctl_.scene());
    for (const auto& e : ctl_.scene()->entities()) {
      gl_canvas_.NewMesh(e.mesh(), e.id());
      if (!e.texture().pixels.empty()) {
        gl_canvas_.UploadTextureForObject(e.id(), &e.texture());
      }
    }
    if (ctl_.ObjectCount() > 0) {
      btn_capture_.set_visible(true);
      btn_raytrace_.set_visible(true);
      btn_objects_.set_visible(true);
      if (!ctl_.HasSelection()) {
        // Nothing was persisted about selection; default to the first
        // object so sliders + HUD have something to show.
        ctl_.SelectOnly(ctl_.scene()->entities().front().id());
      }
    }
  });
}

void MainWindow::onImportClicked() {
  open_file_dialog(*this, "Import model from Wavefront geometry definition",
                   {{"Wavefront .obj", "*.obj"}}, [this](std::string path) {
                     onImportPathChosen(std::move(path));
                   });
}

void MainWindow::onImportPathChosen(std::string path) {
  if (path.empty()) {
    LOG_INFO("GUI", "No file selected.");
    return;
  }
  try {
    ctl_.LoadModel(path);
  } catch (const std::exception& err) {
    LOG_ERR("GUI", "Failed to load OBJ: ");
    std::cerr << err.what() << '\n';
  }
}

void MainWindow::onScaleChange(const Glib::RefPtr<Gtk::Adjustment>& adj) {
  ctl_.SetScale(static_cast<float>(adj->get_value()));
}

void MainWindow::onRotateAround(kAxis axis,
                                const Glib::RefPtr<Gtk::Adjustment>& adj) {
  ctl_.SetRotationDeg(static_cast<ctl::Axis>(axis), adj->get_value());
}

void MainWindow::onAddPrimitive(model::PrimitiveKind kind) {
  // Emits on_model_loaded / on_transform_changed like LoadModel; returns 0
  // (and logs) when the object limit is reached.
  ctl_.AddPrimitive(kind);
}

void MainWindow::onRemoveSelected() {
  if (!ctl_.HasSelection()) return;
  ctl_.RemoveSelected();
  // on_object_removed already refreshes the list when the popover is open,
  // but call again to guarantee a clean state if all objects were removed.
  if (btn_objects_.get_active()) refresh_objects_list();
}

void MainWindow::onRaytraceClicked() {
  ask_resolution_dialog(
      *this,
      [this](std::pair<int, int> res) { onRaytraceResolutionChosen(res); },
      ctl_.kRaytraceRenderMaxW, ctl_.kRaytraceRenderMaxH);
}

void MainWindow::onRaytraceResolutionChosen(std::pair<int, int> res) {
  const int width = res.first;
  const int height = res.second;
  if (width == 0 || height == 0) {
    LOG_INFO("GUI", "Ray tracing cancelled: no resolution given");
    return;
  }

  save_file_dialog(
      *this, "Save ray-traced image", "render.bmp",
      {{"BMP image", "*.bmp"}, {"PNG image", "*.png"}, {"JPEG image", "*.jpg"}},
      [this, width, height](std::string path) {
        onRaytracePathChosen(width, height, std::move(path));
      });
}

void MainWindow::onRaytracePathChosen(int width, int height,
                                      std::string requested) {
  if (requested.empty()) {
    LOG_INFO("GUI", "Ray tracing save cancelled: no path given");
    return;
  }

  btn_raytrace_.set_sensitive(false);

  raytrace_bar_.set_fraction(0.0);
  raytrace_bar_.set_text("0%");
  raytrace_bar_.set_visible(true);
  raytrace_timer_ = Glib::signal_timeout().connect(
      [this] {
        const uint16_t p = ctl_.RaytraceProgress();
        raytrace_bar_.set_fraction(p / 100.0);
        raytrace_bar_.set_text(std::to_string(p) + "%");
        return true;  // stopped by the idle handler below, not here
      },
      100);

  raytrace_worker_ =
      std::jthread{[this, width, height, requested = std::move(requested)] {
        std::string final_path;
        bool ok = false;

        try {
          const auto out = ctl_.RenderRayTraced(width, height);
          if (!out) {
            LOG_WARN("GUI", "Ray tracing returned no image");
          } else {
            final_path = save_rgba_image(requested, ".bmp", out->rgba.data(),
                                         out->w, out->h);
            ok = true;
            LOG_WARN("GUI", "Ray tracing saved to: " + final_path);
          }
        } catch (const std::exception& e) {
          LOG_ERR("GUI", std::string("Ray tracing save failed: ") + e.what());
        }

        Glib::signal_idle().connect(
            [this, ok, fp = std::move(final_path)]() -> bool {
              raytrace_timer_.disconnect();
              raytrace_bar_.set_visible(false);
              btn_raytrace_.set_sensitive(true);
              if (ok) {
                auto preview = Gtk::make_managed<PreviewWindow>(fp);
                preview->show();
              }
              return false;
            });
      }};
}

Gtk::PopoverMenu* MainWindow::createPrimitiveMenu() {
  auto* menu = Gtk::make_managed<Gtk::PopoverMenu>();
  auto* box = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 4);
  box->set_margin(6);

  const struct {
    const char* label;
    model::PrimitiveKind kind;
  } entries[] = {
      {"Sphere", model::PrimitiveKind::Sphere},
      {"Cylinder", model::PrimitiveKind::Cylinder},
      {"Cone", model::PrimitiveKind::Cone},
      {"Cube", model::PrimitiveKind::Cube},
      {"Pyramid", model::PrimitiveKind::Pyramid},
  };
  for (const auto& entry : entries) {
    auto* btn = Gtk::make_managed<Gtk::Button>(entry.label);
    const model::PrimitiveKind kind = entry.kind;
    btn->signal_clicked().connect([this, menu, kind]() {
      menu->popdown();
      onAddPrimitive(kind);
    });
    box->append(*btn);
  }

  menu->set_child(*box);
  return menu;
}

Gtk::Popover* MainWindow::createObjectsPopover() {
  auto* pop = Gtk::make_managed<Gtk::Popover>();
  auto* outer = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 6);
  outer->set_margin(8);
  outer->set_size_request(260, -1);

  auto* header = Gtk::make_managed<Gtk::Label>();
  header->set_markup("<b>Loaded objects</b>");
  header->set_halign(Gtk::Align::START);
  outer->append(*header);

  auto* scroll = Gtk::make_managed<Gtk::ScrolledWindow>();
  scroll->set_policy(Gtk::PolicyType::NEVER, Gtk::PolicyType::AUTOMATIC);
  scroll->set_min_content_height(80);
  scroll->set_max_content_height(260);
  scroll->set_child(objects_list_);
  outer->append(*scroll);

  outer->append(
      *Gtk::make_managed<Gtk::Separator>(Gtk::Orientation::HORIZONTAL));

  auto* remove_btn = Gtk::make_managed<Gtk::Button>("Remove selected");
  remove_btn->add_css_class("destructive-action");
  remove_btn->signal_clicked().connect(
      sigc::mem_fun(*this, &MainWindow::onRemoveSelected));
  outer->append(*remove_btn);

  pop->set_child(*outer);
  return pop;
}

void MainWindow::update_hud() {
  const auto* p = ctl_.Primary();
  if (!p) {
    overlay_.set_info_text("No model selected.");
    return;
  }
  overlay_.set_info_text(ctl_.GetModelInfo(p->mesh()));
}

void MainWindow::refresh_objects_list() {
  while (auto* child = objects_list_.get_first_child()) {
    objects_list_.remove(*child);
  }

  const auto& entities = ctl_.scene()->entities();
  if (entities.empty()) {
    auto* lbl = Gtk::make_managed<Gtk::Label>("(no objects)");
    lbl->add_css_class("dim-label");
    lbl->set_halign(Gtk::Align::START);
    objects_list_.append(*lbl);
    return;
  }

  for (const auto& e : entities) {
    const uint32_t id = e.id();
    auto* cb =
        Gtk::make_managed<Gtk::CheckButton>(file_basename(e.mesh().fname));
    // Set initial state BEFORE connecting — avoids the toggled signal
    // firing during construction (which would re-toggle the selection).
    cb->set_active(ctl_.IsSelected(id));
    cb->signal_toggled().connect([this, id]() { ctl_.ToggleSelection(id); });
    objects_list_.append(*cb);
  }
}

void MainWindow::create_and_save_gif(const int px_w, const int px_h,
                                     const std::string& path) {
  // TODO: barab00lka - use Glib dispatcher instead of jthread here
  // so we don't have chance for UB when interacting GTK/Glib widgets here
  if (path.empty() || path.length() > PATH_MAX) {
    LOG_ERR("GUI", "Saving gif failed: invalid path");
    return;
  }
  save_gif(px_w, px_h, path, screencast_frames_, kGifFrameIntervalCs);
  LOG_WARN("GUI", "[worker_ thread] GIF saved");
}

// Returns default config path if no path retrieved from cmdline arguments
std::string MainWindow::config_path_from_args(int argc, char** argv) {
  std::string value;
  for (int i = 1; i < argc; ++i) {
    const std::string a = argv[i] ? argv[i] : "";
    if (a == "-c" || a == "--config") {
      if (i + 1 >= argc) {
        std::cout << "[GUI]" << "argv: " << a << " requires a path"
                  << std::endl;
        break;
      }
      value = argv[++i];
    } else if (a.rfind("--config=", 0) == 0) {
      value = a.substr(9);
    } else if (a.rfind("-c", 0) == 0 && a.size() > 2 && a[2] != '-') {
      value = a.substr(2);
    } else {
      std::cout << "[GUI]" << "argv: ignored argument: " << a << std::endl;
      continue;
    }
  }
  if (value.empty()) {
    return Glib::get_user_config_dir() + '/' + kDefaultConfig;
  } else {
    return value;
  }
}

void MainWindow::viewport_size_lock() {
  btn_reveal_sidebar_.set_sensitive(false);
  set_size_request(get_size(Gtk::Orientation::HORIZONTAL),
                   get_size(Gtk::Orientation::VERTICAL));
  gl_canvas_.set_expand(false);
  overlay_.set_vexpand(false);
  set_resizable(false);
}
void MainWindow::viewport_size_unlock() {
  gl_canvas_.set_expand();
  overlay_.set_vexpand(false);
  btn_reveal_sidebar_.set_sensitive();
  set_resizable();
  set_size_request();
}
