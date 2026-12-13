#include <gui/glarea_widget.h>

#include <iostream>
#include <memory>

namespace ec::view {

GLAreaWidget::GLAreaWidget() {
  set_size_request(500, 500);
  set_can_focus(false);
  set_can_target(true);
  set_expand(false);

  // set_required_version(3, 0); // check this - maybe breaks GL ES
  // compatibility?
  set_has_depth_buffer(true);
  set_auto_render(false);

  signal_realize().connect(sigc::mem_fun(*this, &GLAreaWidget::onRealize));
  signal_unrealize().connect(sigc::mem_fun(*this, &GLAreaWidget::onUnrealize),
                             false);
  signal_render().connect(sigc::mem_fun(*this, &GLAreaWidget::onRender), false);
  signal_resize().connect(sigc::mem_fun(*this, &GLAreaWidget::onResize));
}

void GLAreaWidget::SetScene(model::SceneSettings* scene) { scene_ = scene; }

void GLAreaWidget::NewMesh(const model::Mesh& m, uint32_t id) {
  if (!get_realized() || renderer_ == nullptr) return;
  make_current();
  renderer_->UploadMesh(m, id);
  queue_render();
}

void GLAreaWidget::RemoveObject(uint32_t id) {
  if (!get_realized() || renderer_ == nullptr) return;
  make_current();
  renderer_->DeleteMesh(id);
  queue_render();
}

void GLAreaWidget::UploadTextureForObject(uint32_t id,
                                          const model::Texture* t) {
  if (!get_realized() || renderer_ == nullptr) return;
  make_current();
  if (t) {
    renderer_->UploadTexture(id, *t);
  } else {
    renderer_->ClearTexture(id);
  }
  queue_render();
}

Vector<uint8_t> GLAreaWidget::CaptureFrame() {
  if (!get_realized() || renderer_ == nullptr) {
    std::cerr << "Framebuffer not available: GLArea not realized\n";
    return {};
  }
  make_current();
  attach_buffers();
  if (scene_) renderer_->RenderFrame(scene_);
  return renderer_->Snapshot();
}

void GLAreaWidget::onRealize() {
  make_current();
  try {
    renderer_ = std::make_unique<view::GLRenderer>();
    throw_if_error();
  } catch (const Gdk::GLError& gle) {
    std::cerr << "GL error during realize: " << gle.domain() << "-"
              << gle.code() << "-" << gle.what() << std::endl;
  }
}

void GLAreaWidget::onUnrealize() {
  make_current();
  renderer_.reset();
}

bool GLAreaWidget::onRender(const Glib::RefPtr<Gdk::GLContext>&) {
  if (renderer_ == nullptr || scene_ == nullptr) return true;
  renderer_->RenderFrame(scene_);
  return true;
}

void GLAreaWidget::onResize(int w, int h) {
  if (w <= 0 || h <= 0) return;
  if (on_resized) on_resized(w, h);
  make_current();
  glViewport(0, 0, w, h);
}

}  // namespace ec::view
