#pragma once
#include "chefkoch.h"
#include <cstdint>
#include <string>

namespace esphome::chefkoch {

// The kitchen page: one tile over the whole page that goes between three views. BOOK is the Kochbuch, page by page from
// A to Z; TYPE a keyboard with the first recipes found under what is typed; FOUND all of them, page by page. A tap on a
// recipe loads it in ha-chefkoch.
//
// Pages of recipes are asked from Home Assistant when they are shown (tessera::send), so the screen holds one of them.
//
// Every view draws with the same parts, made once in create(): a pool of keys, eight recipes and a few labels.
// layout() puts them where the view wants them and hides the rest.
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
  enum class View : uint8_t { BOOK, TYPE, FOUND };
  enum class Act : uint8_t {
    NONE, LETTER, PAGE, SEARCH, BOOK, TYPED, SPACE, ERASE, CLEAR, FIND,
  };
  enum class Look : uint8_t { PLAIN, MAIN, FADED, FIELD };

  static constexpr int KEYS = 52;    // the keyboard with the keys on top is the most
  static constexpr int CARDS = 8;    // the most pictures a tile may have
  static constexpr size_t QUERY_BYTES = 40;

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
    bool own = false;
  };

  const char *text(const char *key) const;
  void show_view(View view);
  void layout();
  void head(const std::string &title);
  void head_key(Act act, const std::string &words, Look look);
  void foot(Act back, bool can_back, Act next, bool can_next, const std::string &middle);
  void layout_book();
  void layout_type();
  void cards(int columns, int rows, int y, int h);
  Key &put(Act act, int arg, const std::string &words, int x, int y, int w, int h, Look look);

  uint32_t ask(const char *service, JsonDocument &request);
  void ask_recipes(int page, char letter = 0);
  void act(const Key &key);
  void open_recipe(const Recipe &recipe);
  void say(const std::string &words);

  Chefkoch *plugin_;
  int width_ = 0, height_ = 0, gap_ = 0, key_h_ = 0, right_ = 0;
  int columns_ = 4, rows_ = 2;
  bool small_ = false, dirty_ = true, known_ = false;
  View view_ = View::BOOK;

  // The parts.
  Key keys_[KEYS];
  int used_ = 0;
  Card cards_[CARDS];
  int cards_used_ = 0;
  lv_obj_t *title_{}, *middle_{}, *empty_{};

  // The page of recipes shown (BOOK, TYPE and FOUND), and the one asked for.
  Recipe recipes_[CARDS];
  int recipes_used_ = 0, page_ = 1, pages_ = 1, total_ = 0, want_page_ = 1, book_page_ = 1;
  char letters_[32] = "";
  bool offline_ = false, have_page_ = false;
  uint32_t asked_recipes_ = 0, recipes_at_ = 0;
  tessera::Text query_;
  uint32_t search_at_ = 0;           // millis() when what is typed is searched, 0 for nothing to search

  uint32_t asked_load_ = 0, asked_at_ = 0;

  // A word for a moment.
  tessera::Text word_;
  uint32_t word_until_ = 0;
};

}  // namespace esphome::chefkoch
