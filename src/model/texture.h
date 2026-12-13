#ifndef MODEL_TEXTURE_H_
#define MODEL_TEXTURE_H_

#include <containers/ec_vector.h>
#include <model/color.h>
#include <model/wireframe_mesh.h>

#include <cstdint>
#include <string>

namespace ec::model {
using ec::Vector;

struct Texture {
  static constexpr int kMaxSize = 1024;

  int width = 0, height = 0;
  Vector<uint8_t> pixels;
  std::string path;

  // // Loads a .bmp file and converts it to RGB. Throws std::invalid_argument
  // // on any failure (unreadable file, unsupported format, or size >
  // kMaxSize).
  static Texture load_from_bmp(const std::string& path);

  // Returns a copy of the given texture with UV edges of
  // the given Mesh drawn onto it using the specified color.
  // UV coordinates are mapped to pixel space with (0,0) at the top-left.
  static Texture with_uv_mapping(const Texture& t, const Mesh& m,
                                 const ColorRGBA& color);
};

}  // namespace ec::model
#endif
