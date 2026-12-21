# Chefkoch

[![Buy Me a Coffee](https://img.shields.io/badge/Buy%20Me%20a%20Coffee-support-yellow?logo=buymeacoffee&logoColor=black)](https://buymeacoffee.com/skornehl)

> **Work in progress (WIP).** This plugin is in its first versions and runs on one kitchen screen so far. Expect
> changes, and please report what does not work.

The kitchen page of a [Tessera](https://github.com/MaxGramser/homeassistant_espscreen) screen for
[ha-chefkoch](https://github.com/skornehl/ha-chefkoch): pick a recipe, buy for it and cook it, all on one page.

- **Cookbook**: your saved recipes with pictures, eight on a page, A to Z. A tap on a letter goes there, a tap on a
  recipe loads it.
- **Search**: a keyboard with the first hits above it while you type, from your cookbook and from Chefkoch. **Show all**
  gives every hit, page by page. A tap on the heart of a recipe saves it in your cookbook on Chefkoch.
- **Ingredients**: tap what you need and put it on the shopping list, or put everything on it at once.
- **Steps**: the current step in the largest font that fits, with **Back**, **Next** (**Done** on the last step) and a
  timer key when the step names a time. A tap on the words goes on (right half) or back (left half).
- **Timer**: what is left of it shows at the top in every view. A tap on it, and a second one to be sure, stops it.

The page follows the cooking: a recipe or a step chosen elsewhere in Home Assistant shows here too.

## Set up

1. Install [ha-chefkoch](https://github.com/skornehl/ha-chefkoch) in Home Assistant, 0.3.0 or later.
2. In Tessera, open Plugins, **Add with a link**, and paste `https://github.com/skornehl/tessera-chefkoch`. Add it to
   your kitchen screen; the screen builds once.
3. In Layout, place the **Kitchen** tile from the library's Plugins group on a page of its own. It needs a screen of
   about 7 inches or more.
4. In the inspector, choose `sensor.chefkoch_kochschritt` as its entity. The rest is optional:

| Option | What it is for |
|---|---|
| Shopping list | The to-do list the ingredients go to; without it there is no key for it. |
| Timer | The timer helper whose remaining time shows. |
| Timer script | Starts the timer of the current step; without it there is no timer key. |
| Timer stop script | Cancels the running timer. |

The keys for back, next and done default to the buttons of ha-chefkoch.

## The older tile: Cooking step

The tile **Cooking step** (3x2 up to the whole page) shows only the current step. It reads a template sensor with the
attributes `rezept`, `schritt`, `schritte_gesamt`, `timer_minuten`, `letzter_schritt` and `teile` (the step's words as
a list, `"\n"` for a new line). New set-ups do not need it.

## Good to know

- Actions it calls: `button.press` (back, next, done) and `script.turn_on` (timer). The screen must be allowed to
  perform actions in Home Assistant.
- It asks Home Assistant for the recipes (`chefkoch.browse`), loads one (`chefkoch.load_recipe`), saves one (`chefkoch.save_recipe`), and gets and buys the
  ingredients (`chefkoch.ingredients`, `chefkoch.add_ingredients_to_list`).

## Privacy

The recipes' pictures come from Chefkoch's picture host (`img.chefkoch-cdn.de`); your Tessera app fetches them, so the
host sees your home's address and which pictures it asks for. What you search and your cookbook go through ha-chefkoch
to Chefkoch. The plugin itself sends nothing anywhere else.

## Releases

Every release has a zip of the plugin folder attached (`tessera-chefkoch-v<version>.zip`), ready to unpack into `/config/tessera-plugins/chefkoch/`.

## Support

If this saves you time, you can [buy me a coffee](https://buymeacoffee.com/skornehl).
