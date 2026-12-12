import type { Game } from "../theme/types";
import { launcher, releases } from "./shared";

export default {
  id: "f1_manager_24",
  name: "F1 Manager 2024",
  title: "Swofty Launcher",
  icon: "sliders",
  accent: "#e8102e",
  prefix: "/f1-manager-2024/",
  landing: "/f1-manager-2024/",
  docs: "/f1-manager-2024/guide/",
  store: "https://store.steampowered.com/app/2591280/",
  disclaimer: "Not affiliated with Frontier Developments or Formula 1.",
  tabs: [
    {
      id: "users",
      text: "Users",
      icon: "book",
      groups: [
        {
          text: "Getting started",
          items: [
            { text: "Introduction", link: "/f1-manager-2024/guide/" },
            { text: "Playing with the launcher", link: "/f1-manager-2024/guide/playing" },
          ],
        },
        {
          text: "In the launcher",
          items: [
            { text: "DB Editor", link: "/f1-manager-2024/guide/db-editor" },
            { text: "Custom tracks", link: "/f1-manager-2024/guide/tracks" },
          ],
        },
        launcher,
        releases,
      ],
    },
    {
      id: "developers",
      text: "Developers",
      icon: "code",
      mono: true,
      groups: [
        {
          text: "Start here",
          items: [
            { text: "Your first addon", link: "/f1-manager-2024/addons/", icon: "file" },
            { text: "The template", link: "/f1-manager-2024/addons/template", icon: "file" },
            { text: "swofty.json", link: "/f1-manager-2024/addons/manifest", icon: "file" },
            { text: "How the core loads", link: "/f1-manager-2024/core", icon: "file" },
          ],
        },
        {
          text: "The core API",
          items: [
            { text: "load(api)", link: "/f1-manager-2024/api/", icon: "file" },
            { text: "Slots and styles", link: "/f1-manager-2024/api/slots", icon: "file" },
            { text: "Data and session", link: "/f1-manager-2024/api/data", icon: "file" },
            { text: "Events", link: "/f1-manager-2024/api/events", icon: "file" },
            { text: "The SWOFTY menu", link: "/f1-manager-2024/api/menu", icon: "file" },
            { text: "Game modules", link: "/f1-manager-2024/api/game", icon: "file" },
          ],
        },
        {
          text: "Game content",
          items: [
            { text: "Database addons", link: "/f1-manager-2024/addons/database", icon: "file" },
            { text: "Track addons", link: "/f1-manager-2024/addons/tracks", icon: "file" },
            { text: "Pak addons", link: "/f1-manager-2024/addons/paks", icon: "file" },
          ],
        },
      ],
    },
  ],
} satisfies Game;
