# Camera projection

For an add-on that moves a camera and has to keep something it draws on the moved picture, such as the name tags over the cars.

## Wrap the projection

`Ui_Camera_ProjectPointToClip` turns a world position into clip coordinates for a view. Wrap it through the core, so several add-ons can share it:

```cpp
#include <swofty/game.hpp>
#include <swofty/mixin.hpp>
#include <swofty/view.hpp>

SWOFTY_WRAP(Ui_Camera_ProjectPointToClip, float *, float *out_clip, const float *point, uint32_t view, uint8_t rebuild)
{
    float eye[3];
    if (swofty::view::eye(view, eye))
    {
        // eye is where this view's camera stands, in the same coordinates as point
    }
    return orig(out_clip, point, view, rebuild);
}
```

| Argument | Meaning |
|---|---|
| `out_clip` | four floats the game writes; divide x and y by w for the position on screen |
| `point` | the world position, three floats |
| `view` | which view's camera, 0 to 3 |
| `rebuild` | not 0 to compose the matrix again |

The function returns `out_clip`.

The game keeps **one** copy of the world to clip matrix. It composes it on the first call, when `rebuild` is not 0, and on the first call after the game has dropped the copy. Any other call uses the copy whatever `view` says, so its result can belong to another view than the one `eye` was asked for. To move what is projected, change `point`, or change the result after `orig`.

## A view's eye position

`swofty::view::eye(view, out)` writes the world position of that view's camera. It returns false, and leaves `out` alone, for a view above 3, on a core without the `SwoftyCoreViewEye` export, and on a game build where the core does not find the camera matrices. A view the game has not set up yet reads as the game left it.

## Builds

The binding and the read were checked on Steam 1.0.145 (26566308). The EA App build has not been checked.
