#ifndef GUI_PREVIEW_WINDOW_H_
#define GUI_PREVIEW_WINDOW_H_

#include <containers/ec_vector.h>
#include <gtkmm/applicationwindow.h>
#include <gtkmm/picture.h>

#include <string>

namespace ec::view {

// Standalone preview window showing a rendered image
class PreviewWindow : public Gtk::ApplicationWindow {
 public:
  // Build from an RGBA pixel buffer.
  PreviewWindow(const Vector<uint8_t>& rgba, int width, int height,
                const std::string& title);
  // Build from a saved image file (PNG/JPEG/BMP).
  explicit PreviewWindow(const std::string& file_path);
  ~PreviewWindow() override = default;

 private:
  void set_image(const Glib::RefPtr<Gdk::Pixbuf>& pixbuf);
  Gtk::Picture picture_;
};

}  // namespace ec::view

#endif  // GUI_PREVIEW_WINDOW_H_
