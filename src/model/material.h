#ifndef MODEL_MATERIAL_H_
#define MODEL_MATERIAL_H_

#include <model/color.h>

namespace ec::model {

struct MaterialProperties {
  ColorRGBA base_color = {0.5f, 0.5f, 0.5f, 1.0f};
  float transparency() const { return 1.0f - base_color.a; }
  float reflection = 0.1f;
  float roughness = 0.5f;
  float refractive_index = 1.5f;
};

}  // namespace ec::model

#endif
