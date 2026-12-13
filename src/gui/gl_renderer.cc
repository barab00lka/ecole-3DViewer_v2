#include <epoxy/gl.h>
#include <gui/gl_renderer.h>
#include <misc/logger.h>

#include <cstddef>
#ifndef NDEBUG
#include <format>
#endif

namespace ec::view {

GLRenderer::~GLRenderer() { gpu_objects_.clear(); }

Vector<uint8_t> GLRenderer::Snapshot(int width, int height) {
  int x, y;
  GLint viewport[4];
  glGetIntegerv(GL_VIEWPORT, viewport);
  x = viewport[0];
  y = viewport[1];
  if (width == -1) {
    width = viewport[2];
  } else {
    assert(width >= viewport[2]);
  }
  if (height == -1) {
    height = viewport[3];
  } else {
    assert(height >= viewport[3]);
  }

  Vector<uint8_t> pixels(width * height * kFramebufferChannels);
  glPixelStorei(GL_PACK_ALIGNMENT, 1);
  glReadPixels(x, y, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
  LOG_INFO("Renderer",
           std::format("read px from framebuf; w:{} h:{}", width, height));
  return pixels;
}

void GLRenderer::UploadMesh(const model::Mesh& mesh, uint32_t id) {
  if (mesh.vertex_count == 0 || mesh.polygon_count == 0) return;

  auto [it, inserted] =
      gpu_objects_.try_emplace(id);  // try_emplace lets us update if id exists
  GpuObject* g = &it->second;
  if (!inserted) *g = GpuObject{};  // destroys old gpu object via glDelete

  g->id = id;
  g->index_count = static_cast<GLsizei>(mesh.facets.size());
  g->vertex_count = static_cast<GLsizei>(mesh.vertex_count);

  glGenVertexArrays(1, &g->vao);
  glBindVertexArray(g->vao);

  glGenBuffers(1, &g->vbo);
  glBindBuffer(GL_ARRAY_BUFFER, g->vbo);
  glBufferData(GL_ARRAY_BUFFER,
               g->vertex_count * sizeof(model::VertexAttributes),
               mesh.vertices.data(), GL_STATIC_DRAW);

  glGenBuffers(1, &g->ebo);
  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, g->ebo);
  glBufferData(GL_ELEMENT_ARRAY_BUFFER, g->index_count * sizeof(GLuint),
               mesh.facets.data(), GL_STATIC_DRAW);

  // Wireframe indices: each triangle -> 3 segments (6 indices)
  Vector<GLuint> wireframe_indices;
  wireframe_indices.reserve(mesh.facets.size() * 2);
  for (std::size_t i = 0; i + 2 < mesh.facets.size(); i += 3) {
    GLuint a = mesh.facets[i];
    GLuint b = mesh.facets[i + 1];
    GLuint c = mesh.facets[i + 2];
    wireframe_indices.push_back(a);
    wireframe_indices.push_back(b);
    wireframe_indices.push_back(b);
    wireframe_indices.push_back(c);
    wireframe_indices.push_back(c);
    wireframe_indices.push_back(a);
  }
  glGenBuffers(1, &g->wireframe_ebo);
  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, g->wireframe_ebo);
  glBufferData(GL_ELEMENT_ARRAY_BUFFER,
               wireframe_indices.size() * sizeof(GLuint),
               wireframe_indices.data(), GL_STATIC_DRAW);
  g->wireframe_index_count = static_cast<GLsizei>(wireframe_indices.size());

  glEnableVertexAttribArray(0);
  glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE,
                        sizeof(model::VertexAttributes),
                        reinterpret_cast<const void*>(
                            offsetof(model::VertexAttributes, Position)));
  glEnableVertexAttribArray(1);
  glVertexAttribPointer(
      1, 3, GL_FLOAT, GL_FALSE, sizeof(model::VertexAttributes),
      reinterpret_cast<const void*>(offsetof(model::VertexAttributes, Normal)));
  glEnableVertexAttribArray(2);
  glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE,
                        sizeof(model::VertexAttributes),
                        reinterpret_cast<const void*>(
                            offsetof(model::VertexAttributes, TexCoords)));

  glBindBuffer(GL_ARRAY_BUFFER, 0);
  glBindVertexArray(0);
  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
}

void GLRenderer::DeleteMesh(uint32_t id) { gpu_objects_.erase(id); }

void GLRenderer::UploadTexture(uint32_t id, const model::Texture& t) {
  auto it = gpu_objects_.find(id);
  if (it == gpu_objects_.end()) return;
  GpuObject* gpu = &it->second;
  if (t.pixels.empty() || t.width <= 0 || t.height <= 0) {
    ClearTexture(id);
    return;
  }
  if (!gpu->tex_id) glGenTextures(1, &gpu->tex_id);
  glBindTexture(GL_TEXTURE_2D, gpu->tex_id);
  glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, t.width, t.height, 0, GL_RGB,
               GL_UNSIGNED_BYTE, t.pixels.data());
  glGenerateMipmap(GL_TEXTURE_2D);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER,
                  GL_LINEAR_MIPMAP_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
  glBindTexture(GL_TEXTURE_2D, 0);
}

void GLRenderer::ClearTexture(uint32_t id) {
  auto it = gpu_objects_.find(id);
  if (it == gpu_objects_.end()) return;
  GpuObject* gpu = &it->second;
  if (!gpu) return;
  if (gpu->tex_id) glDeleteTextures(1, &gpu->tex_id);
  gpu->tex_id = 0;
}

void GLRenderer::RenderFrame(model::SceneSettings* const cur_scene) {
  const model::ColorRGBA bg = cur_scene->col_bg();
  glClearBufferfv(GL_COLOR, 0, reinterpret_cast<const GLfloat*>(&bg));
  const GLfloat d = 1.0f;
  glClearBufferfv(GL_DEPTH, 0, &d);
  if (cur_scene->is_floor_enabled()) RenderFloor(cur_scene->camera());

  if (cur_scene->entities().empty()) return;

  auto& shad = objects_shader_;
  glUseProgram(shad.get_program_id());

  // Scene-wide uniforms (set once per frame)
  // Point lights
  const auto& point_lights = cur_scene->point_lights();
  const int num_lights = static_cast<int>(point_lights.size());
  shad.set_u_int("uNumPointLights", num_lights);

  // Prepare arrays for point lights
  float light_pos[18];       // 6 lights * 3 components
  float light_color[18];     // 6 lights * 3 components
  float light_intensity[6];  // 6 lights
  bool light_enabled[6];     // 6 lights

  int idx = 0;
  for (auto it = point_lights.begin(); it != point_lights.end() && idx < 6;
       ++it, ++idx) {
    const auto& pl = *it;
    light_pos[idx * 3 + 0] = pl.pos.x;
    light_pos[idx * 3 + 1] = pl.pos.y;
    light_pos[idx * 3 + 2] = pl.pos.z;
    light_color[idx * 3 + 0] = pl.col.r;
    light_color[idx * 3 + 1] = pl.col.g;
    light_color[idx * 3 + 2] = pl.col.b;
    light_intensity[idx] = pl.intensity;
    light_enabled[idx] = pl.enabled;
  }

  shad.set_u_float3_array("uLightPos", light_pos, num_lights);
  shad.set_u_float3_array("uLightColor", light_color, num_lights);
  shad.set_u_float_array("uLightIntensity", light_intensity, num_lights);
  shad.set_u_bool_array("uLightEnabled", light_enabled, num_lights);

  const auto ac = cur_scene->ambient_col();
  shad.set_u_float3("uAmbientColor", ac.r, ac.g, ac.b);
  shad.set_u_float("uAmbientIntensity", cur_scene->ambient_intens());
  const auto cp = cur_scene->cam_pos();
  shad.set_u_float3("uViewPos", cp.x, cp.y, cp.z);

  // Per-object
  for (const auto& entity : cur_scene->entities()) {
    auto it = gpu_objects_.find(entity.id());
    if (it == gpu_objects_.end()) continue;
    auto gpu = &it->second;

    const model::Appearance& style = entity.style();

    shad.set_u_mat4("uMVP", cur_scene->mvp_mat4(entity.model()));
    shad.set_u_mat4("uModelMatrix", entity.model_mat4());
    shad.set_u_mat4("uNormalMatrix", entity.normal_mat4());

    glBindVertexArray(gpu->vao);
    glEnable(GL_DEPTH_TEST);

    if (style.obj_shading == model::ShadingStyle::None) {
      // Wireframe
      const bool draw_dashed = style.style_lines == model::EdgeStyle::Dashed;
      shad.set_u_int("isWireframe", true);
      glEnable(GL_BLEND);
      glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
      glLineWidth(style.line_size);
      shad.set_u_int("uDashedEdges", draw_dashed);
      shad.set_u_float3("uColor", style.col_edge.r, style.col_edge.g,
                        style.col_edge.b);
      glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, gpu->wireframe_ebo);
      glDrawElements(GL_LINES, gpu->wireframe_index_count, GL_UNSIGNED_INT, 0);
      if (draw_dashed) shad.set_u_int("uDashedEdges", false);
      glDisable(GL_BLEND);
      glDisable(GL_DEPTH_TEST);  // points on top in wireframe mode
    } else {
      // Shaded
      shad.set_u_int("isWireframe", false);
      shad.set_u_int("uFlatShading",
                     style.obj_shading == model::ShadingStyle::Flat ? 1 : 0);
      shad.set_u_float("uRoughness", style.material_.roughness);
      shad.set_u_int("uHasTex", gpu->tex_id ? 1 : 0);
      if (gpu->tex_id) {
        glActiveTexture(GL_TEXTURE0);
        shad.set_u_int("uTex", 0);
        glBindTexture(GL_TEXTURE_2D, gpu->tex_id);
      } else {
        shad.set_u_float3("uColor", style.material_.base_color.r,
                          style.material_.base_color.g,
                          style.material_.base_color.b);
      }
      glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, gpu->ebo);
      glDrawElements(GL_TRIANGLES, gpu->index_count, GL_UNSIGNED_INT, 0);
    }

    // Vertices (points)
    if (style.style_vt != model::VertexStyle::None) {
      shad.set_u_int("uCircleVertices",
                     style.style_vt == model::VertexStyle::Circles ? 1 : 0);
      shad.set_u_float3("uColor", style.col_vt.r, style.col_vt.g,
                        style.col_vt.b);
      shad.set_u_float("uPointSize", style.vertex_size);
      glEnable(GL_PROGRAM_POINT_SIZE);
      glDrawArrays(GL_POINTS, 0, gpu->vertex_count);
      shad.set_u_int("uCircleVertices", false);
    }
  }

  // Cleanup
  glEnable(GL_DEPTH_TEST);
  glBindTexture(GL_TEXTURE_2D, 0);
  glBindVertexArray(0);
  glUseProgram(0);
}

void GLRenderer::InitFloor() {
  constexpr int v_count = 12;
  float quad[v_count] = {-1, -1, 1, -1, 1, 1, -1, -1, 1, 1, -1, 1};
  auto g = &overlay_grid_;

  glGenVertexArrays(1, &g->vao);
  glBindVertexArray(g->vao);

  glGenBuffers(1, &g->vbo);
  glBindBuffer(GL_ARRAY_BUFFER, g->vbo);
  glBufferData(GL_ARRAY_BUFFER, v_count * sizeof(*quad), quad, GL_STATIC_DRAW);

  glEnableVertexAttribArray(0);
  glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), nullptr);

  glBindBuffer(GL_ARRAY_BUFFER, 0);
  glBindVertexArray(0);
}

void GLRenderer::RenderFloor(const model::Camera& viewport,
                             const model::ColorRGBA& grid_col) {
  auto& shad = overlay_grid_shader_;
  glUseProgram(shad.get_program_id());

  glBindVertexArray(overlay_grid_.vao);
  glDisable(GL_CULL_FACE);
  glDepthMask(GL_FALSE);
  glEnable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

  shad.set_u_mat4("uViewProj",
                  (viewport.projection() * viewport.view()).data());
  const auto p = viewport.cam_pos();
  shad.set_u_float3("uViewPos", p.x, p.y, p.z);

  const float zFar = viewport.clip_planes().far;
  shad.set_u_float("uGridSize", zFar);
  shad.set_u_float("uFadeDist", zFar * 0.9f);
  // TODO: barab00lka - remove constants
  shad.set_u_float("uOpacity", grid_col.a);
  shad.set_u_float3("uColor", grid_col.r, grid_col.g, grid_col.b);
  shad.set_u_float3("uAxisColorX", 0.85f, 0.25f, 0.25f);
  shad.set_u_float3("uAxisColorZ", 0.25f, 0.85f, 0.25f);

  glDrawArrays(GL_TRIANGLES, 0, 6);
  goto cleanup;

cleanup:
  glDepthMask(GL_TRUE);
  glDisable(GL_BLEND);
  glEnable(GL_CULL_FACE);
  glBindVertexArray(0);
  glUseProgram(0);
}

}  // namespace ec::view
