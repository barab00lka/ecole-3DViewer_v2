#include <gdkmm/pixbuf.h>
#include <gui/preview_window.h>

#include <memory>

namespace ec::view {

PreviewWindow::PreviewWindow(const Vector<uint8_t>& rgba, int width, int height,
                             const std::string& title) {
  set_title(title);
  set_default_size(width, height);

  // create_from_data does NOT take ownership of the buffer, and the by-value
  // `rgba` parameter is destroyed when this constructor returns. Move it into
  // a shared_ptr and hand the shared_ptr to the pixbuf via the destroy_slot
  // overload — the slot captures the shared_ptr, so the buffer survives until
  // the pixbuf is finalized.
  auto pixbuf = Gdk::Pixbuf::create_from_data(
      rgba.data(), Gdk::Colorspace::RGB, /*has_alpha=*/true, 8, width, height,
      /*rowstride=*/width * 4,
      [rgba](const guint8*) { /* `data` held alive by the capture */ });
  set_image(pixbuf);
}

PreviewWindow::PreviewWindow(const std::string& file_path) {
  set_title("Ray Traced Preview");
  auto pixbuf = Gdk::Pixbuf::create_from_file(file_path);
  if (pixbuf) {
    const int w = pixbuf->get_width();
    const int h = pixbuf->get_height();
    set_default_size(w, h);
  }
  set_image(pixbuf);
}

void PreviewWindow::set_image(const Glib::RefPtr<Gdk::Pixbuf>& pixbuf) {
  if (pixbuf) {
    picture_.set_pixbuf(pixbuf);
  }
  picture_.set_can_shrink(true);
  picture_.set_content_fit(Gtk::ContentFit::SCALE_DOWN);
  picture_.set_expand(false);
  set_child(picture_);
}

}  // namespace ec::view
