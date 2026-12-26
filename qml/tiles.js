// Tile math for the zoomed viewer, in source pixels
.pragma library

// Content rect of a view turned by turn degrees (clockwise) back to source coordinates of a w x h image
function toSource(r, turn, w, h) {
    const pts = [[r.x, r.y], [r.x + r.width, r.y], [r.x, r.y + r.height], [r.x + r.width, r.y + r.height]];
    let x0 = Infinity, y0 = Infinity, x1 = -Infinity, y1 = -Infinity;
    for (const [cx, cy] of pts) {
        let sx = cx, sy = cy;
        if (turn === 90) { sx = cy; sy = h - cx; }
        else if (turn === 180) { sx = w - cx; sy = h - cy; }
        else if (turn === 270) { sx = w - cy; sy = cx; }
        x0 = Math.min(x0, sx); y0 = Math.min(y0, sy); x1 = Math.max(x1, sx); y1 = Math.max(y1, sy);
    }
    return Qt.rect(x0, y0, x1 - x0, y1 - y0);
}

// [{key, url, px, py, pw, ph}] covering rect at the level that matches devZoom (device px per source px)
function wanted(images, path, rect, devZoom, w, h) {
    const level = images.levelForZoom(devZoom);
    const info = images.levelInfo(path, level);
    if (!info.cols || rect.width <= 0 || rect.height <= 0)
        return [];
    const span = info.tileSize / info.scale;
    const c0 = Math.max(0, Math.floor(rect.x / span)), c1 = Math.min(info.cols - 1, Math.floor((rect.x + rect.width - 0.01) / span));
    const r0 = Math.max(0, Math.floor(rect.y / span)), r1 = Math.min(info.rows - 1, Math.floor((rect.y + rect.height - 0.01) / span));
    const out = [];
    for (let ty = r0; ty <= r1; ++ty)
        for (let tx = c0; tx <= c1; ++tx)
            out.push({ key: level + "/" + tx + "/" + ty, url: images.tileUrl(path, level, tx, ty), px: tx * span, py: ty * span,
                       pw: Math.min(span, w - tx * span), ph: Math.min(span, h - ty * span) });
    return out;
}

// Makes model hold exactly rows (by key), keeping rows that stay so their images are not reloaded
function sync(model, rows) {
    const want = {};
    rows.forEach(r => want[r.key] = r);
    for (let i = model.count - 1; i >= 0; --i) {
        const k = model.get(i).key;
        if (want[k])
            delete want[k];
        else
            model.remove(i);
    }
    for (const k in want)
        model.append(want[k]);
}
