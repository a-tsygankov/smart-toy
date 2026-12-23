// A picture of the page itself, for a mark. Browsers have no call for it, so
// the page is drawn from its own markup (an SVG foreignObject); where that is
// refused, its boxes and words are painted one by one.
function cssText() {
    let out = "";
    for (const sheet of document.styleSheets) {
        try {
            for (const rule of sheet.cssRules)
                out += rule.cssText + "\n";
        }
        catch { /* another site's sheet */ }
    }
    return out;
}
function visibleCanvases(root) {
    return [...root.querySelectorAll("canvas")].filter((c) => c.width && c.getClientRects().length);
}
function pasteCanvases(ctx, root) {
    for (const c of visibleCanvases(root)) {
        const r = c.getBoundingClientRect(), radius = getComputedStyle(c).borderTopLeftRadius;
        const px = radius.endsWith("%") ? (r.width * parseFloat(radius)) / 100 : parseFloat(radius) || 0;
        ctx.save();
        ctx.beginPath();
        ctx.roundRect(r.left, r.top, r.width, r.height, px);
        ctx.clip();
        ctx.drawImage(c, r.left, r.top, r.width, r.height);
        ctx.restore();
    }
}
async function fromMarkup(ctx, root, width, height) {
    const copy = root.cloneNode(true);
    const from = [root, ...root.querySelectorAll("*")], to = [copy, ...copy.querySelectorAll("*")];
    from.forEach((el, i) => {
        const c = to[i];
        if (el instanceof HTMLInputElement) {
            c.setAttribute("value", el.value);
            if (el.checked)
                c.setAttribute("checked", "");
        }
        else if (el instanceof HTMLTextAreaElement)
            c.textContent = el.value;
        else if (el instanceof HTMLOptionElement)
            c.toggleAttribute("selected", el.selected);
        if (el.scrollTop && c.firstElementChild instanceof HTMLElement)
            c.firstElementChild.style.marginTop = -el.scrollTop + "px";
    });
    for (const el of copy.querySelectorAll("script, link, dialog, iframe, .su-toasts, .su-hint"))
        el.remove();
    const body = new XMLSerializer().serializeToString(copy);
    const attrs = [...document.documentElement.attributes].filter((a) => a.name.startsWith("data-") || a.name === "style")
        .map((a) => `${a.name}="${a.value.replace(/&/g, "&amp;").replace(/"/g, "&quot;").replace(/</g, "&lt;")}"`).join(" ");
    const svg = `<svg xmlns="http://www.w3.org/2000/svg" ${attrs} width="${width}" height="${height}"><style><![CDATA[${cssText()}]]></style>` +
        `<foreignObject x="0" y="0" width="100%" height="100%">${body}</foreignObject></svg>`;
    const image = new Image();
    await new Promise((ok, fail) => {
        const timer = setTimeout(() => fail(new Error("too slow")), 2500);
        image.onload = () => { clearTimeout(timer); ok(); };
        image.onerror = () => { clearTimeout(timer); fail(new Error("not drawable")); };
        image.src = "data:image/svg+xml;charset=utf-8," + encodeURIComponent(svg);
    });
    ctx.drawImage(image, 0, 0, width, height);
    ctx.getImageData(0, 0, 1, 1); // throws where the browser marks the canvas unreadable
}
function byHand(ctx, root, width, height) {
    const page = getComputedStyle(document.body).backgroundColor;
    ctx.fillStyle = page === "rgba(0, 0, 0, 0)" ? "#fff" : page;
    ctx.fillRect(0, 0, width, height);
    ctx.textBaseline = "middle";
    const paint = (el, clip) => {
        if (el instanceof HTMLDialogElement || el instanceof SVGElement || el.matches(".su-toasts, .su-hint"))
            return;
        const s = getComputedStyle(el), r = el.getBoundingClientRect();
        if (s.display === "none" || s.visibility === "hidden")
            return;
        // An empty box can still hold fixed content, as the body does here.
        if (r.height && (r.bottom < clip.top || r.top > clip.bottom))
            return;
        if (r.height && s.backgroundColor !== "rgba(0, 0, 0, 0)") {
            ctx.fillStyle = s.backgroundColor;
            ctx.beginPath();
            ctx.roundRect(r.left, r.top, r.width, r.height, Math.min(parseFloat(s.borderTopLeftRadius) || 0, r.height / 2));
            ctx.fill();
        }
        ctx.fillStyle = s.color;
        ctx.font = `${s.fontWeight} ${s.fontSize} ${s.fontFamily}`;
        if (el instanceof HTMLInputElement || el instanceof HTMLTextAreaElement)
            ctx.fillText(el.value || el.placeholder, r.left + 10, r.top + r.height / 2, r.width - 20);
        const inner = r.height && (s.overflowY === "auto" || s.overflowY === "scroll" || s.overflowY === "hidden") ? r : clip;
        ctx.save();
        if (inner === r) {
            ctx.beginPath();
            ctx.rect(r.left, r.top, r.width, r.height);
            ctx.clip();
        }
        for (const child of el.childNodes) {
            if (child instanceof Element)
                paint(child, inner);
            else if (child instanceof Text && child.data.trim()) {
                const range = document.createRange();
                // Word by word, so wrapped lines land where they are on screen.
                for (const m of child.data.matchAll(/\S+/g)) {
                    range.setStart(child, m.index);
                    range.setEnd(child, m.index + m[0].length);
                    const b = range.getBoundingClientRect();
                    if (b.width) {
                        ctx.fillStyle = s.color;
                        ctx.font = `${s.fontWeight} ${s.fontSize} ${s.fontFamily}`;
                        ctx.fillText(m[0], b.left, b.top + b.height / 2);
                    }
                }
            }
        }
        ctx.restore();
    };
    paint(root, new DOMRect(0, 0, width, height));
}
/** The window as a JPEG data URL, or "" when nothing could be drawn. */
export async function captureWindow(o = {}) {
    const root = o.root ?? document.body, width = innerWidth, height = innerHeight;
    if (!width || !height)
        return "";
    const scale = Math.min(Math.max(1, Math.min(2, devicePixelRatio)), (o.maxWidth ?? 1280) / width);
    const make = () => {
        const c = document.createElement("canvas");
        c.width = Math.round(width * scale);
        c.height = Math.round(height * scale);
        const ctx = c.getContext("2d");
        ctx.scale(scale, scale);
        return { c, ctx };
    };
    try {
        let picture = make();
        try {
            await fromMarkup(picture.ctx, root, width, height);
        }
        catch {
            picture = make();
            byHand(picture.ctx, root, width, height);
        }
        pasteCanvases(picture.ctx, root);
        for (const quality of [0.82, 0.65, 0.45, 0.25]) {
            const url = picture.c.toDataURL("image/jpeg", quality);
            if (url.length <= (o.maxBytes ?? 290 * 1024))
                return url;
        }
    }
    catch (e) {
        console.warn("window picture:", e);
    }
    return "";
}
