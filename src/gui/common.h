#ifndef GUI_COMMON_H
#define GUI_COMMON_H
#include <containers/ec_vector.h>
#include <gdkmm/rgba.h>
#include <gtkmm/box.h>
#include <gtkmm/colordialog.h>
#include <gtkmm/colordialogbutton.h>
#include <gtkmm/eventcontrollerkey.h>
#include <gui/defines.h>
#include <model/color.h>

namespace ec::view {

Gdk::RGBA to_gdk(model::ColorRGBA c);
Gdk::RGBA negative(Gdk::RGBA color);
std::string file_basename(const std::string& path);
std::string to_lower(std::string s);
bool has_ext(const std::string& p, const std::string& ext);
// Writes an RGBA8 buffer (top-row first, width*height*4 bytes) to
// `requested_path`. If no recognized image extension is present
// (.png/.jpg/.jpeg/.bmp), `default_ext` is appended. Format is chosen by
// the extension. If `flip_vertically` is true, the row order is reversed
// before saving — pass true for bottom-up buffers such as glReadPixels
// output. Returns the final path actually written.
//
// Throws std::exception on I/O failure (so callers can report / log).
std::string save_rgba_image(const std::string& requested_path,
                            const std::string& default_ext, const uint8_t* rgba,
                            int width, int height,
                            bool flip_vertically = false,
                            bool has_alpha=true);

// Non-blocking modal dialog asking the user for a resolution.
// Width and height are clamped to [1, 1920] and [1, 1440] respectively,
// matching RayTracer::RenderAt's internal limits.
//
// `on_result` is invoked exactly once, with {0, 0} if the user cancels or
// closes the window. The dialog self-destructs after the callback returns.
void ask_resolution_dialog(Gtk::Window& parent,
                           sigc::slot<void(std::pair<int, int>)> on_result,
                           size_t max_w, size_t max_h);

// Non-blocking file-dialog helpers. `on_result` is called once with the
// selected path, or with an empty string if the user cancelled.
void open_file_dialog(
    Gtk::Window& parent, const std::string& title,
    const Vector<std::pair<std::string, std::string>>& filters,
    sigc::slot<void(std::string)> on_result,
    const std::string& initial_folder = ".");

void save_file_dialog(
    Gtk::Window& parent, const std::string& title,
    const std::string& initial_name,
    const Vector<std::pair<std::string, std::string>>& filters,
    sigc::slot<void(std::string)> on_result,
    const std::string& initial_folder = ".");

Glib::RefPtr<Gtk::EventControllerKey> make_key_controller(
    std::pair<guint, std::function<void()>> binding);

std::pair<Gtk::Box*, Gtk::ColorDialogButton*> createColorRow(
    const std::string& label, const Gdk::RGBA& initial,
    bool with_alpha = false);
}  // namespace ec::view
#endif
