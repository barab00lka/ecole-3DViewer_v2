#include <gdkmm/pixbuf.h>
#include <giomm/liststore.h>
#include <gtkmm/adjustment.h>
#include <gtkmm/button.h>
#include <gtkmm/error.h>
#include <gtkmm/filedialog.h>
#include <gtkmm/filefilter.h>
#include <gtkmm/grid.h>
#include <gtkmm/label.h>
#include <gtkmm/spinbutton.h>
#include <gtkmm/window.h>
#include <gui/common.h>

#include <cctype>
#include <cstring>
#include <stdexcept>

namespace ec::view {

Gdk::RGBA to_gdk(model::ColorRGBA c) {
  Gdk::RGBA gcol;
  gcol.set_rgba(c.r, c.g, c.b, c.a);
  return gcol;
}

Gdk::RGBA negative(Gdk::RGBA color) {
  return Gdk::RGBA{1.0f - color.get_red(), 1.0f - color.get_green(),
                   1.0f - color.get_blue()};
}

std::string file_basename(const std::string& path) {
  auto pos = path.find_last_of("/\\");
  return pos == std::string::npos ? path : path.substr(pos + 1);
}

std::string to_lower(std::string s) {
  for (auto& c : s) {
    c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  }
  return s;
}

bool has_ext(const std::string& p, const std::string& ext) {
  return p.size() >= ext.size() &&
         to_lower(p.substr(p.size() - ext.size())) == ext;
}

std::pair<Gtk::Box*, Gtk::ColorDialogButton*> createColorRow(
    const std::string& label, const Gdk::RGBA& initial, bool with_alpha) {
  auto* row = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL);
  if (!label.empty()) row->append(*Gtk::make_managed<Gtk::Label>(label));
  row->set_homogeneous();
  row->set_hexpand();

  auto dialog = Gtk::ColorDialog::create();
  dialog->set_title(label);
  dialog->set_with_alpha(with_alpha);

  auto* btn = Gtk::make_managed<Gtk::ColorDialogButton>(dialog);
  btn->set_rgba(initial);
  row->append(*btn);
  return {row, btn};
}

Glib::RefPtr<Gtk::EventControllerKey> make_key_controller(
    std::pair<guint, std::function<void()>> binding) {
  auto ctl = Gtk::EventControllerKey::create();
  ctl->set_propagation_phase(Gtk::PropagationPhase::CAPTURE);

  const guint keyval = binding.first;
  std::function<void()> action = std::move(binding.second);

  ctl->signal_key_pressed().connect(
      [keyval, action](guint kv, guint, Gdk::ModifierType) -> bool {
        if (kv != keyval) return false;
        action();
        return true;
      },
      false);

  return ctl;
}

std::string save_rgba_image(const std::string& requested_path,
                            const std::string& default_ext, const uint8_t* rgba,
                            int width, int height, bool flip_vertically,bool has_alpha) {
  if (width <= 0 || height <= 0) {
    throw std::invalid_argument("save_rgba_image: invalid dimensions");
  }
  if (rgba == nullptr) {
    throw std::invalid_argument("save_rgba_image: null buffer");
  }

  std::string sPath = requested_path;

  const bool ends_jpg = has_ext(sPath, ".jpg") || has_ext(sPath, ".jpeg");
  const bool ends_png = has_ext(sPath, ".png");
  const bool ends_bmp = has_ext(sPath, ".bmp");
  if (!ends_jpg && !ends_png && !ends_bmp) {
    sPath += default_ext;
  }

  const std::string format = (has_ext(sPath, ".jpg") || has_ext(sPath, ".jpeg"))
                                 ? "jpeg"
                             : has_ext(sPath, ".png") ? "png"
                                                      : "bmp";

  const std::size_t pixel_count =
      static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
  const std::size_t src_stride = static_cast<std::size_t>(width) * (has_alpha ? 4 : 3);

  // JPEG has no alpha, and pixbuf's JPEG encoder corrupts 4-channel input
  // into a 1-component grayscale file. Feed it a 3-channel RGB copy.
  if (format == "jpeg") {
    auto& jpg_data = rgba;
    if (has_alpha) {
      Vector<uint8_t> rgb(pixel_count * 3);
      for (int y = 0; y < height; ++y) {
        const int sy = flip_vertically ? (height - 1 - y) : y;
        const uint8_t* src = rgba + static_cast<std::size_t>(sy) * src_stride;
        uint8_t* dst = rgb.data() + static_cast<std::size_t>(y) * width * 3;
        for (int x = 0; x < width; ++x) {
          dst[x * 3] = src[x * 4];
          dst[x * 3 + 1] = src[x * 4 + 1];
          dst[x * 3 + 2] = src[x * 4 + 2];
        }
      }
      jpg_data = rgb.data();
    }
    Gdk::Pixbuf::create_from_data(jpg_data, Gdk::Colorspace::RGB,
                                  /*has_alpha=*/false, 8, width, height,
                                  /*rowstride=*/width * 3)
        ->save(sPath, format);
    return sPath;
  }

  // PNG and BMP both support real alpha — pass the RGBA buffer through.
  const int rowstride = width * (has_alpha ? 4 : 3);
  if (flip_vertically) {
    Vector<uint8_t> flipped(pixel_count * (has_alpha ? 4 : 3));
    for (int y = 0; y < height; ++y) {
      const std::size_t sy = static_cast<std::size_t>(height - 1 - y);
      std::memcpy(flipped.data() + static_cast<std::size_t>(y) * src_stride,
                  rgba + sy * src_stride, src_stride);
    }
    Gdk::Pixbuf::create_from_data(flipped.data(), Gdk::Colorspace::RGB,
                                  has_alpha, 8, width, height,
                                  rowstride)
        ->save(sPath, format);
  } else {
    // create_from_data is zero-copy; the buffer must outlive the pixbuf.
    // We call ->save() synchronously, so that holds.
    Gdk::Pixbuf::create_from_data(rgba, Gdk::Colorspace::RGB,
                                  has_alpha, 8, width, height,
                                  rowstride)
        ->save(sPath, format);
  }
  return sPath;
}

void ask_resolution_dialog(Gtk::Window& parent,
                           sigc::slot<void(std::pair<int, int>)> on_result,
                           size_t max_w, size_t max_h) {
  // Heap-allocated so it outlives this call; self-deletes on hide.
  auto* dialog = new Gtk::Window();
  dialog->set_title("Ray tracing resolution");
  dialog->set_modal(true);
  dialog->set_transient_for(parent);
  dialog->set_resizable(false);
  dialog->set_hide_on_close(true);
  dialog->set_destroy_with_parent(true);  // safe teardown if parent goes first

  auto* box = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 8);
  box->set_margin(12);
  dialog->set_child(*box);

  auto* info =
      Gtk::make_managed<Gtk::Label>("Max " + std::to_string(max_w) + " × " +
                                    std::to_string(max_h) + " pixels.");
  info->set_xalign(0.0f);
  info->add_css_class("dim-label");
  box->append(*info);

  auto w_adj = Gtk::Adjustment::create(800, 1, max_w, 1, 100);
  auto h_adj = Gtk::Adjustment::create(600, 1, max_h, 1, 100);
  auto* w_spin = Gtk::make_managed<Gtk::SpinButton>(w_adj, 1, 0);
  auto* h_spin = Gtk::make_managed<Gtk::SpinButton>(h_adj, 1, 0);
  w_spin->set_numeric(true);
  h_spin->set_numeric(true);

  auto* grid = Gtk::make_managed<Gtk::Grid>();
  grid->set_row_spacing(4);
  grid->set_column_spacing(8);
  grid->set_halign(Gtk::Align::CENTER);
  grid->attach(*Gtk::make_managed<Gtk::Label>("Width"), 0, 0);
  grid->attach(*w_spin, 1, 0);
  grid->attach(*Gtk::make_managed<Gtk::Label>("Height"), 0, 1);
  grid->attach(*h_spin, 1, 1);
  box->append(*grid);

  auto* btns = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 5);
  btns->set_halign(Gtk::Align::END);
  auto* cancel = Gtk::make_managed<Gtk::Button>("_Cancel", true);
  auto* ok = Gtk::make_managed<Gtk::Button>("_Render", true);
  ok->add_css_class("suggested-action");
  btns->append(*cancel);
  btns->append(*ok);
  box->append(*btns);

  // Delivered on hide — whether triggered by OK, Cancel, or the titlebar X.
  auto result = std::make_shared<std::pair<int, int>>(0, 0);

  ok->signal_clicked().connect([dialog, result, w_spin, h_spin] {
    *result = {w_spin->get_value_as_int(), h_spin->get_value_as_int()};
    dialog->set_visible(false);
  });
  cancel->signal_clicked().connect([dialog] { dialog->set_visible(false); });

  dialog->signal_hide().connect([dialog, result, on_result] {
    on_result(*result);
    delete dialog;
  });

  dialog->set_visible(true);
}
Glib::RefPtr<Gio::ListStore<Gtk::FileFilter>> build_filters(
    const Vector<std::pair<std::string, std::string>>& specs) {
  auto store = Gio::ListStore<Gtk::FileFilter>::create();
  for (const auto& [label, pattern] : specs) {
    auto f = Gtk::FileFilter::create();
    f->set_name(label);
    f->add_pattern(pattern);
    store->append(f);
  }
  return store;
}

void open_file_dialog(
    Gtk::Window& parent, const std::string& title,
    const Vector<std::pair<std::string, std::string>>& filters,
    sigc::slot<void(std::string)> on_result,
    const std::string& initial_folder) {
  auto dialog = Gtk::FileDialog::create();
  dialog->set_title(title);
  dialog->set_modal(true);
  dialog->set_initial_folder(Gio::File::create_for_path(initial_folder));

  if (!filters.empty()) {
    auto store = build_filters(filters);
    dialog->set_filters(store);
    dialog->set_default_filter(store->get_item(0));
  }

  // `dialog` captured by value keeps the RefPtr alive through the async call.
  dialog->open(parent, [dialog, on_result = std::move(on_result)](
                           const Glib::RefPtr<Gio::AsyncResult>& res) {
    std::string result;
    try {
      auto file = dialog->open_finish(res);
      if (file) result = file->get_path();
    } catch (const Gtk::DialogError& e) {
      if (e.code() != Gtk::DialogError::Code::DISMISSED) {
        LOG_INFO("GUI", std::string("File dialog error: ") + e.what());
      }
    }
    on_result(std::move(result));
  });
}

void save_file_dialog(
    Gtk::Window& parent, const std::string& title,
    const std::string& initial_name,
    const Vector<std::pair<std::string, std::string>>& filters,
    sigc::slot<void(std::string)> on_result,
    const std::string& initial_folder) {
  auto dialog = Gtk::FileDialog::create();
  dialog->set_title(title);
  dialog->set_modal(true);
  dialog->set_initial_name(initial_name);
  dialog->set_initial_folder(Gio::File::create_for_path(initial_folder));

  if (!filters.empty()) {
    auto store = build_filters(filters);
    dialog->set_filters(store);
    dialog->set_default_filter(store->get_item(0));
  }

  dialog->save(parent, [dialog, on_result = std::move(on_result)](
                           const Glib::RefPtr<Gio::AsyncResult>& res) {
    std::string result;
    try {
      auto file = dialog->save_finish(res);
      if (file) result = file->get_path();
    } catch (const Gtk::DialogError& e) {
      if (e.code() != Gtk::DialogError::Code::DISMISSED) {
        LOG_INFO("GUI", std::string("File dialog error: ") + e.what());
      }
    }
    on_result(std::move(result));
  });
}
}  // namespace ec::view
