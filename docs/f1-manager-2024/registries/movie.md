---
title: movie
description: A movie record replaces one of F1 Manager 2024's videos, the title sequence at startup or a new career's video, with an MP4 in the addon. Swofty Std's own startup intro is one.
---

# movie

A `movie` record replaces one of the game's videos with an MP4 in the addon. Its key names the video. At **Play**, the launcher puts the file at the stock video's path in the pak it builds. The game's own file stays as it is.

```json [registry/movies.json]
{
  "records": [
    { "registry": "movie", "key": "startup", "data": { "file": "movies/intro.mp4" } },
    {
      "registry": "movie",
      "key": "new_career",
      "data": { "file": "movies/team.mp4", "when": { "option": "team_video", "is": true } }
    }
  ]
}
```

- **`file`**: the MP4, from the addon's folder. It ends in `.mp4` and is an MP4 file.
- **`when`**: the record applies while one of the addon's own options matches. The launcher reads it when it builds: a change applies at the next **Play**. See [Conditions](/f1-manager-2024/std/#conditions).
- One movie per key. Two records on one key are a [conflict](/f1-manager-2024/std/conflicts): the player's pick, else the higher `priority`, else the later addon in load order.
- `movie` records apply at **Play** only. They aren't in `registry.json`.

## Movies

```text
startup         when the game starts, before the main menu    Movies/Title/F1_Final_Comp_RENDER_25FPS_1.mp4
new_career      when a new career starts                      Movies/NewCareer/INGAME_CAREER_VIDEO.mp4
create_a_team   when a new Create a Team career starts        Movies/NewCareer/INGAME_CAT_VIDEO.mp4
```

The paths are below `F1Manager24/Content/`. The stock `startup` video is the 45 s title sequence with the driver cards.

## The video

H.264, High or Main profile, 8-bit 4:2:0, 1920x1080, with an AAC track for the sound. The game plays it through Windows Media Foundation and moves on when it ends. ffmpeg makes one from any video:

```sh
ffmpeg -i in.mov -c:v libx264 -profile:v high -crf 16 -pix_fmt yuv420p -c:a aac -b:a 160k -movflags +faststart intro.mp4
```

## The Swofty startup intro

Swofty Std plays a 6 second Swofty logo intro as the `startup` movie. Its setting, **Swofty startup intro** (`startup_intro`) in the Library's [**Swofty** card](/f1-manager-2024/guide/playing#library), is on by default and applies at the next **Play**. An addon's `startup` record takes its place, without a conflict. With every addon off, **Play** still places Swofty Std's pak for the intro.

The video and its generator are vmknolle's work. The generator writes the F1 Manager 2024 file with `--format f1m`:

```sh
python addons/swoftymod/startup_intro/tools/make_intro.py --logo logo.png --format f1m --out out
```

It writes `out/startup.mp4`, about 5 MB, and needs Python 3, numpy, Pillow and ffmpeg. `--format mp4 f1m` renders F1 25's and F1 Manager 2024's in one pass. To make an F1 25 intro, see [Make a startup video](/make/startup-video).

## At Play

The build log names each movie:

```text
movie startup: the Swofty startup intro (swofty.core option startup_intro)
```

```text
movie startup: yourname.my-intro/startup
movie new_career: yourname.my-intro/new_career is off by its when
```

A record that can't be used is left out with a warning:

```text
yourname.my-intro: registry/movies.json: movie title is left out: the movies are startup, new_career, create_a_team
yourname.my-intro: registry/movies.json: movie startup is left out: movies/intro.mp4 is not an MP4 file
```

<!-- TODO(docs): from the intro lane's movie schema (games/f1_manager_24/std/schemas/movie.json) and movies.rs (1cd0edcac), the no-addon placing (5a404e24b), make_intro.py --format f1m (8abd0afb8) and notes/intro.md. Not proven in game yet (intro lane step 4). The Swofty card is the launch lane's 637b4c09d (game_addons.rs side_core_card, games/core_options.rs); the value is kept in addon-data/swofty.core/options.json. Add a screenshot of the card. The build lines are from the code: replace them with a box build's. -->
