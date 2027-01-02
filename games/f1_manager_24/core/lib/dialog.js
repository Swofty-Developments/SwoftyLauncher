// One dialog in its own root. The game ships Preact 8, where render(null, root) appends an empty text node and leaves what
// was there mounted: the node render returns is kept and merged over, and a closed dialog is an empty element.
define(["require", "exports"], function (require, exports) {
    "use strict";
    Object.defineProperty(exports, "__esModule", { value: true });

    function mount(preact, root) {
        let node = null;
        return (vnode) => {
            if (!vnode && !node)
                return;
            node = preact.render(vnode || preact.h("i", null), root, node || undefined);
        };
    }

    exports.mount = mount;
});
