---
title: Slots and styles
description: Mount Preact components into named slots above F1 Manager 2024's interface, add stylesheets and fonts from the addon's folder, and hide stock elements with injected rules. Never replace a stock JS or CSS file.
---

# Slots and styles

An addon draws in **slots**: named places in a layer above the game's interface. It changes the stock interface by hiding elements with injected rules, never by replacing the game's JS or CSS.

```js [ui/swofty/addons/yourname.speed-badge/main.js]
define(["require", "exports"], function (require, exports) {
    "use strict";
    Object.defineProperty(exports, "__esModule", { value: true });

    exports.load = function (api) {
        const h = api.h;

        api.fonts.register("SpeedBadge Mono", "fonts/SpeedBadgeMono-Regular.ttf");
        api.fonts.register("SpeedBadge Mono", "fonts/SpeedBadgeMono-Bold.ttf", { weight: "bold" });
        api.css("main.css");
        api.hide(".SimSpeedDisplay_root", { screen: "weekend" });

        function Badge(props) {
            return h("div", { className: "speed-badge swofty-interactive", onClick: props.onToggle },
                h("img", { src: api.url("img/clock.svg") }),
                h("span", null, props.paused ? "PAUSED" : "LIVE"));
        }

        let paused = false;
        const badge = api.slots.mount("weekend.top", Badge, { paused, onToggle: () => api.log.info("badge clicked") });
        api.every(250, () => {
            if (api.session.paused !== paused) {
                paused = api.session.paused;
                badge.update({ paused, onToggle: () => api.log.info("badge clicked") });
            }
        });
    };
});
```

```css [ui/swofty/addons/yourname.speed-badge/main.css]
.speed-badge {
    display: flex;
    flex-direction: row;
    align-items: center;
    padding: 0.6vh 1.2vh;
    background-color: rgba(14, 16, 24, 0.86);
    font-family: "SpeedBadge Mono", F1Font, sans-serif;
    font-weight: bold;
    font-size: 1.8vh;
    color: var(--whiteColor, #ffffff);
}

.speed-badge img {
    width: 2vh;
    height: 2vh;
    margin-right: 0.8vh;
}
```

## Slots

```js
const mount = api.slots.mount(slot, Component, props, { keep });
mount.update(props);     // renders the component again with new props
mount.remove();
mount.element;           // the mount's container
```

`Component` is a Preact component, a class or a function. Each mount has its own Preact root: an error in one never breaks another.

```text
screen, screen.<area>      every screen
weekend, weekend.<area>    the race weekend session view
menu, menu.<area>          the main menu
hub, hub.<area>            the team hub
```

`<area>` is `top-left`, `top`, `top-right`, `left`, `center`, `right`, `bottom-left`, `bottom` or `bottom-right`. The bare name, such as `weekend`, is the whole screen. An area stacks its mounts in a column from its corner, 2vh in from the edge.

- A mount is unmounted while its screen isn't showing, and mounted again when it shows. `keep: true` hides it instead and keeps its state.
- The layer ignores the mouse. Give an element `pointer-events: auto`, or the class `swofty-interactive`, to click it.
- `api.slots.names()` lists every slot.

<!-- TODO(docs): the uicore README marks the hub slots provisional; drop this comment once they are proven in game. -->

## A component that draws itself again

```js
api.slots.mount("weekend.top-right", () => api.ui.ticker(250, () =>
    h("div", { className: "gap-box" }, "Lap " + api.session.lap)));
```

`api.ui.ticker(every, render)` is `h(api.ui.Ticker, { every, render })`: a component that calls `render()` every `every` ms while it is mounted.

## Screens

```js
api.screen.current        // "weekend", "mainmenu", "hub" or "other"
api.screen.view           // "Frontend", "TeamManagement", "RaceWeekend", …
api.screen.is("weekend")
api.on("screen", (e) => api.log.info(e.previous + " -> " + e.id));
```

`weekend` is the race weekend's session view, `mainmenu` the main menu and `hub` the team hub. Any other screen of a view is `other`.

## Styles

```js
api.css("main.css");                                   // a stylesheet from the addon's folder; its url()s resolve next to it
api.cssText(".gap-box { color: var(--f1Red); }");      // a stylesheet from a string; its url()s resolve against the view's page
api.url("img/clock.svg");                              // the file's absolute URL, for <img src> and inline backgroundImage
api.cssText(".gap-box { background-image: url(" + api.url("img/stripe.svg") + "); }");
```

Gameface is not a browser:

- Layout is flexbox. There is no `display: block` or `grid`.
- Sizes in `vh` follow the game's resolution.
- The game's colours are CSS variables: `--whiteColor`, `--f1Red`, `--accent`, `--team1` to `--team10` and more.

## Fonts

```js
api.fonts.register("SpeedBadge Mono", "fonts/SpeedBadgeMono-Regular.ttf");
api.fonts.register("SpeedBadge Mono", "fonts/SpeedBadgeMono-Bold.ttf", { weight: "bold", style: "normal" });
```

`register(family, path, { weight, style })` adds a font from the addon's folder as an `@font-face` for `font-family` in the addon's CSS. `weight` and `style` are `normal` unless given. Register each weight of a family on its own.

The game's own fonts are `F1Font`, `DisplayFont` and `ParagraphFont`. Registering one of those names replaces the game's font in that view, with a warning in the log. Give your families a name of your own, such as your addon's name.

## Hiding stock elements

```js
api.hide(".SimSpeedDisplay_root");                                        // every screen, display: none
api.hide(".RaceInfoBar_root", { screen: "weekend" });                     // only on the race weekend view
api.hide(".RaceInfoBar_root", { screen: ["weekend", "hub"], mode: "visibility" });
```

`hide(selector, { screen, mode })` injects a rule:

- `screen`: a screen id or a list. Without it, the rule holds on every screen.
- `mode`: `"display"` for `display: none`, `"visibility"` for `visibility: hidden`, `"opacity"` for `opacity: 0` with clicks off. `"display"` unless given.

The stock class names are in the game's own files under `UIGameface/js/project/` and `UIGameface/css/project/`, such as `RaceInfoBar_root` in `js/project/modules/raceWeekend/RaceInfoBar.js`.
