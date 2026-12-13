#ifndef GUI_GL_RENDERER_H_
#define GUI_GL_RENDERER_H_
#include <containers/ec_vector.h>
#include <epoxy/gl.h>
#include <gui/glsl-embed.h>
#include <gui/shader_manager.h>
#include <model/scene.h>
#include <model/texture.h>
#include <model/wireframe_mesh.h>

#include <cstdint>
#include <unordered_map>
#include <utility>

namespace ec::view {
using ec::Vector;
using std::unordered_map;

class GLRenderer {
 public:
  static constexpr int kFramebufferChannels = 4;

  GLRenderer()
      : gpu_objects_(5),
        objects_shader_(kVertexShaderSrc, kFragmentShaderSrc),
        overlay_grid_shader_(kOverlayGridVertexShaderSrc,
                             kOverlayGridFragShaderSrc) {
    InitFloor();
  }
  GLRenderer(const GLRenderer&) = delete;
  ~GLRenderer();

 public:
  Vector<uint8_t> Snapshot(int width = -1, int height = -1);
  void RenderFrame(model::SceneSettings* const cur_scene);

  void UploadMesh(const model::Mesh& m, uint32_t id);
  void DeleteMesh(uint32_t id);
  void UploadTexture(uint32_t id, const model::Texture& t);
  void ClearTexture(uint32_t id);
  void InitFloor();
  void RenderFloor(const model::Camera& viewport,
                   const model::ColorRGBA& grid_col = {.5f, .5f, .5f, .5f});

 protected:
  struct GpuObject {
    GpuObject() = default;
    GpuObject(const GpuObject&) = delete;
    GpuObject& operator=(const GpuObject&) = delete;
    GpuObject(GpuObject&& o) noexcept { swap(o); }
    GpuObject& operator=(GpuObject&& o) noexcept {
      swap(o);
      return *this;
    }
    ~GpuObject() {
      if (vao) glDeleteVertexArrays(1, &vao);
      if (vbo) glDeleteBuffers(1, &vbo);
      if (ebo) glDeleteBuffers(1, &ebo);
      if (wireframe_ebo) glDeleteBuffers(1, &wireframe_ebo);
      if (tex_id) glDeleteTextures(1, &tex_id);
    }
    void swap(GpuObject& o) noexcept {
      std::swap(vao, o.vao);
      std::swap(vbo, o.vbo);
      std::swap(ebo, o.ebo);
      std::swap(wireframe_ebo, o.wireframe_ebo);
      std::swap(tex_id, o.tex_id);
    }

    uint32_t id = 0;
    GLuint vao = 0, vbo = 0, ebo = 0, wireframe_ebo = 0;
    GLuint tex_id = 0;
    GLsizei index_count = 0;
    GLsizei vertex_count = 0;
    GLsizei wireframe_index_count = 0;
  };

 private:
  unordered_map<uint32_t, GpuObject> gpu_objects_;
  ShaderMngr objects_shader_, overlay_grid_shader_;

  GpuObject overlay_grid_;
};

}  // namespace ec::view
#endif
