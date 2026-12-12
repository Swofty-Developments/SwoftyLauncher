---
title: std.ui
description: std.ui.mount draws a component of the addon in one of Swofty Std's named areas, for interface that replaces no stock element, with styles from the addon's folder.
---

# std.ui

`std.ui.mount(area, Component, props)` draws a component in a named area of a screen. It is for interface that replaces nothing, such as a new panel. To replace or hide a stock element, use a [`ui.element`](/f1-manager-2024/registries/ui-element) record.

```js [ui/swofty/addons/yourname.weather-strip/main.js]
define([], function () {
    var std;

    function Strip(props) {
        var h = std.h;
        var s = std.race.session;
        return h("div", { className: "weather-strip" + (props.compact ? " compact" : "") },
            h("img", { src: std.url("img/clock.svg") }),
            h("span", null, s.timeRemaining === null ? "" : Math.ceil(s.timeRemaining / 60) + " min"));
    }

    return {
        load: function (s) {
            std = s;
            std.css("main.css");
            var strip = std.ui.mount("race.top-right", Strip, { compact: false });
            std.events.on("session:end", function () { strip.update({ compact: true }); });
        },
    };
});
```

```css [ui/swofty/addons/yourname.weather-strip/main.css]
.weather-strip { display: flex; flex-direction: row; align-items: center; padding: 0.5vh 1vh; background-color: rgba(0, 0, 0, 0.7); font-family: F1Font; font-size: 1.5vh; color: var(--whiteColor); }
.weather-strip img { width: 1.6vh; height: 1.6vh; margin-right: 0.6vh; }
.weather-strip.compact { padding: 0.2vh 0.6vh; }
```

`mount` gives a handle: `update(props)` draws the component again with new props, `remove()` takes it out.

<!-- TODO(docs): the area names are today's slot names renamed for std (core: weekend.top-right etc. -> race.*?); check them, the handle and the screen names against the uicore lane's std. -->

## Areas

```text
race.top-left      race.top       race.top-right
race.left          race.center    race.right
race.bottom-left   race.bottom    race.bottom-right

menu.<area>        the main menu, with the same nine areas
hub.<area>         the team hub
```

- An area draws over the stock interface. It ignores the mouse: give an element `pointer-events: auto` to click it.
- Several components in one area stack in a column from its corner, in load order.
- A component is taken out while its screen isn't showing, and drawn again when it shows.
- Each mount has its own Preact root: an error in one never breaks another.

## Styles

```js
std.css("main.css");                 // a stylesheet from the addon's folder; its url()s resolve next to it
std.url("img/clock.svg");            // the file's absolute URL, for <img src> and inline styles
```

Gameface, the game's interface engine, lays out with flexbox only. Sizes in `vh` follow the game's resolution. The game's fonts are `F1Font`, `DisplayFont` and `ParagraphFont`, and its colours CSS variables such as `--whiteColor` and `--f1Red`. Fonts of your own come from [`font`](/f1-manager-2024/registries/font) records.
