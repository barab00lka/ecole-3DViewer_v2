#ifndef GUI_GLAREA_WIDGET_H_
#define GUI_GLAREA_WIDGET_H_

#include <containers/ec_vector.h>
#include <gtkmm/glarea.h>
#include <gtkmm/widget.h>
#include <gui/gl_renderer.h>
#include <model/scene.h>
#include <model/texture.h>
#include <model/wireframe_mesh.h>

#include <cstdint>
#include <functional>
#include <memory>

namespace ec::view {
using ec::Vector;

class GLAreaWidget : public Gtk::GLArea {
 public:
  GLAreaWidget();
  ~GLAreaWidget() override = default;

  void SetScene(model::SceneSettings* scene);

  void NewMesh(const model::Mesh& m, uint32_t id);
  void RemoveObject(uint32_t id);
  void UploadTextureForObject(uint32_t id, const model::Texture* t);

  Vector<uint8_t> CaptureFrame();

  std::function<void(int, int)> on_resized;

 protected:
  void onRealize();
  void onUnrealize();
  bool onRender(const Glib::RefPtr<Gdk::GLContext>&);
  void onResize(int w, int h);

 private:
  std::unique_ptr<GLRenderer> renderer_;
  model::SceneSettings* scene_ = nullptr;
};

}  // namespace ec::view

#endif
