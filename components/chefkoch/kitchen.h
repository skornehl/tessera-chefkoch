#pragma once
#include "chefkoch.h"
#include <cstdint>
#include <string>

namespace esphome::chefkoch {

// The kitchen page: one tile over the whole page with the Kochbuch, page by page from A to Z. A tap on a recipe loads it
// in ha-chefkoch.
//
// Pages of recipes are asked from Home Assistant when they are shown (tessera::send), so the screen holds one of them.
// The parts are made once in create(); layout() puts them in their places and hides the rest.
class Kitchen : public tessera::Tile {
 public:
  explicit Kitchen(Chefkoch *plugin);
  ~Kitchen() override;
  void create(const tessera::TileContext &c) override;
  void on_state(JsonObjectConst data) override;
  void on_tick(uint32_t epoch) override;
  void on_theme() override;
  void on_tap() override;
  bool tap_repeats() override;
  // The answer to a question of this tile (Chefkoch::on_message); false when the question was not this tile's.
  bool answer(uint32_t re, bool ok, JsonObjectConst result);

 private:
  enum class Act : uint8_t { NONE, LETTER, PAGE };
  enum class Look : uint8_t { PLAIN, MAIN, FADED };

  static constexpr int KEYS = 29;    // the letters and the two keys of the pages
  static constexpr int CARDS = 8;    // the most pictures a tile may have

  struct Key {
    lv_obj_t *box = nullptr, *label = nullptr;
    int x = 0, y = 0, w = 0, h = 0;
    Act act = Act::NONE;
    int arg = 0;
  };
  struct Card {
    lv_obj_t *box = nullptr, *picture = nullptr, *title = nullptr, *meta = nullptr;
    int x = 0, y = 0, w = 0, h = 0;
  };
  struct Recipe {
    char id[24] = "", title[100] = "", image[16] = "", letter = 0;
    int minutes = 0;
    float rating = 0;
  };

  const char *text(const char *key) const;
  void layout();
  void head(const std::string &title);
  void foot(Act back, bool can_back, Act next, bool can_next, const std::string &middle);
  void layout_book();
  void cards(int columns, int rows, int y, int h);
  Key &put(Act act, int arg, const std::string &words, int x, int y, int w, int h, Look look);

  uint32_t ask(const char *service, JsonDocument &request);
  void ask_recipes(int page, char letter = 0);
  void act(const Key &key);
  void open_recipe(const Recipe &recipe);
  void say(const std::string &words);

  Chefkoch *plugin_;
  int width_ = 0, height_ = 0, gap_ = 0, key_h_ = 0;
  int columns_ = 4, rows_ = 2;
  bool small_ = false, dirty_ = true;

  // The parts.
  Key keys_[KEYS];
  int used_ = 0;
  Card cards_[CARDS];
  int cards_used_ = 0;
  lv_obj_t *title_{}, *middle_{}, *empty_{};

  // The page of recipes shown, and the one asked for.
  Recipe recipes_[CARDS];
  int recipes_used_ = 0, page_ = 1, pages_ = 1, total_ = 0, want_page_ = 1;
  char letters_[32] = "";
  bool have_page_ = false;
  uint32_t asked_recipes_ = 0, recipes_at_ = 0;

  uint32_t asked_load_ = 0, asked_at_ = 0;

  // A word for a moment.
  tessera::Text word_;
  uint32_t word_until_ = 0;
};

}  // namespace esphome::chefkoch
