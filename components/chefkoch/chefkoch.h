#pragma once
#include "esphome/core/component.h"
#include "esphome/components/smart_display/plugin_api.h"

namespace esphome::chefkoch {

class Kitchen;

// The plugin: two tile types. "kitchen" is a whole page to choose a recipe, buy for it and cook it (kitchen.h), "step"
// only the current step of the recipe ha-chefkoch is cooking.
class Chefkoch : public Component, public tessera::Plugin {
 public:
  void setup() override;
  float get_setup_priority() const override { return setup_priority::DATA; }
  void on_message(JsonObjectConst message) override;

  void add(Kitchen *kitchen);
  void remove(Kitchen *kitchen);

 private:
  tessera::List<Kitchen *> kitchens_;   // the kitchen tiles there are, each hears the answers to its own questions
};

}  // namespace esphome::chefkoch
