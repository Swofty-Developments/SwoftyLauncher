---
title: How much a track can hold
description: The fixed limits a track with a lot of scenery can reach in F1 25, what happens past each one, and which can be raised.
---

# How much a track can hold

A track with a lot of scenery can load without an error and still lose objects, show only shadows or crash. This page lists the limits known so far. Most of them are not in the game's messages. [Add a track](/make/track#keep-the-object-count-below-24000) has the short advice for authors, and [What crashes the game](/reference/crash-causes) lists crashes by address.

**How sure** says what a row rests on:

- **Seen**: tested in game with a track.
- **Read**: comes from the game's code (Steam 1.0.141). No track has been tested at the limit.
- **Not known**: a guess or an open question.

## Objects and trees

| Limit | Value | Past it | Can it be raised? | How sure |
|---|---|---|---|---|
| `Renderer.maxStaticInstances`, `Renderer.maxPVSRenderInstances` | 24,500 and 24,800 in `config.xml` | Nothing by itself. The game only reserves memory for this many. The lists grow when they are full | Raising them brings nothing | Read |
| Objects of one list the camera check can take | About 26,600 | The check writes past its own memory, which can crash the game | No. It needs a new version of the game's function | Read |
| Moving parts with their own number (wheels, loose parts, drivers) | 16,384 | A new part gets number 0, which all later parts share | No | Read |
| Objects with a number from the track's visibility data (PVS) | 28,500 numbers | The number is used without a check, so it points past the table | No. Use lower numbers | Read |
| One SpeedTree model | 3,900 drawn, 6,002 not | Almost the whole track is missing | Not known. The place in the code hasn't been found | Seen |
| Trees in one layer | 9,358 drawn, 18,758 only as shadows | The trees are missing, their shadows stay | Not known. It may be the limit per tree model again | Seen |
| One ordinary model | 18,148 of one sponsor board drawn. On another track, 4,418 of one barrier lost those after about 4,097 | The later ones are missing | Not known. The two tests don't agree yet | Seen |
| Model parts, all loaded models together | 94,208 | The game stops itself (`0xDEADDEAD`) | Not tested. The most in use at once in our logs was 71,338 | Read |
| Ray tracing: static and animated objects | 26,624 and 49,152 | The rest is left out of ray tracing, with a line in the game's log | Not tested | Read |

The stock Spa places 24,878 objects, more than `maxStaticInstances`, and works. The setting is only the size the list starts with, and not every placed object is a model.

One test raised both settings to 60,000, and the game crashed in the camera check minutes later. That track held only 10,545 objects, so no limit in this table explains the crash. Its cause isn't known.

## Drawing one frame

These depend on what the camera sees, not on what the track holds. That's why a track can look right in one place and lose objects in another.

| Limit | Value | Past it | Can it be raised? | How sure |
|---|---|---|---|---|
| Buffer for objects drawn in groups | 6,000,000 bytes, at least 160 per visible object | Those objects are drawn without grouping, which is slower | Not tested | Read |
| Drawing memory of one scene | Set per scene, value not known | The object isn't drawn. The game logs `Couldn't allocate SCB memory` when that log channel is on | Not known | Read |
| Drawing commands of one scene | Set per scene, value not known | The object isn't drawn, or the game may crash | Not known | Read |
| Messages from the game to its renderer | 262,144 bytes per buffer | The rest of that frame goes through slower buffers. The game logs `Message queue overflow!` | Not needed. Nothing is lost | Seen |

A full drawing memory could be why a track with too many trees shows only shadows or crowds. No test has shown that yet. To check it on such a track, start the game with `SWOFTY_GAME_LOG_CHANNELS=default,TRACE:info` and look for `Couldn't allocate SCB memory` in `loader.log` ([the game's own log](/reference/std/logging#the-game-s-own-log)).

## Ground and AI

| Limit | Value | Past it | Can it be raised? | How sure |
|---|---|---|---|---|
| Collision tiles | 1,500 (`PhysicsWorld.maxLargeGeoms`), shared with other large collision objects | The last tiles are missing without a message, and cars fall through the ground | Yes. Swofty's core raises it to 8,192 | Seen |
| TrackInfo height tiles | 99 | A crash as the session ends | Yes, with `SWOFTY_TRACKINFO_TILES=on` | Seen |
| AI markers of one kind on one route | 256 | A crash as the track loads. Swofty's core guards it | Not needed. Keep to about 200 | Seen |
| AI gates | 65,535 | Slower only | Not needed | Read |
| Track limit volumes | 65,535, about 21,800 sections | The wrong volume is used | Not needed | Read |
| Marshal light zones | 21 | Wrong telemetry data | No. Merge zones | Read |

## Memory

| Limit | Value | Past it | Can it be raised? | How sure |
|---|---|---|---|---|
| `GAME_DEFAULT` memory (AI tables) | 390 MiB, 1,024 MiB with Swofty | The game stops itself | Yes, with `SWOFTY_GAME_HEAP_MB` | Seen |
| `RACE` memory | 20 MiB, 64 MiB with Swofty | The game stops itself | Yes, with `SWOFTY_RACE_HEAP_MB` | Seen |
| Largest single resource while loading (`EGO_ERP_TEMP`) | 500 MiB in flight | The game stops itself | Not tested. Split the resource | Read |
| Ground cover (`groundCoverMaxInstances`, `groundCover2MaxInstances`) | 75,000 and 150,000 in `config.xml` | Not known | Not known | Read |
| Texture views, buffers and surfaces (`hintMaxSRVs`, `hintMaxBuffers`, `hintMaxSurfaces`) | 44,000, 25,000 and 8,000 in `config.xml` | Not known. They may be only starting sizes | Not known | Read |

No fixed number was found for crowds, lights, decals or trackside cameras. That doesn't mean there is none.
