// The game's own layers for a test: a page's document over `layers`, and one layer with what is drawn in it.
export function layer(priority, ...shows) {
    return { getAttribute: () => String(priority), getElementsByClassName: (name) => (shows.includes(name) ? [{}] : []) };
}

export function layered(layers) {
    return { getElementsByClassName: (name) => (name === "LayerCollection" ? [{ children: layers }] : []) };
}
