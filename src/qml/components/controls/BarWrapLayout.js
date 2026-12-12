.pragma library

// The arithmetic behind BarWrapRow and the preview's transport bar.

function greedy(widths, limit, spacing) {
    const out = []
    let line = []
    let used = 0
    for (let i = 0; i < widths.length; ++i) {
        const next = line.length === 0 ? widths[i] : used + spacing + widths[i]
        // The slack absorbs rounding: the same widths added in another order.
        if (line.length > 0 && next > limit + 0.01) {
            out.push(line)
            line = [i]
            used = widths[i]
        } else {
            line.push(i)
            used = next
        }
    }
    if (line.length > 0)
        out.push(line)
    return out
}

// Splits items into as few lines as fit `available`, then evens the lines out, so eight buttons
// become 4 + 4 rather than 7 + 1. Returns [[item index, ...], ...]. An item wider than
// `available` gets a line of its own. With no width yet (<= 0) everything stays on one line.
function lines(widths, available, spacing) {
    if (available <= 0)
        return greedy(widths, Infinity, spacing)
    const fewest = greedy(widths, available, spacing)
    if (fewest.length < 2)
        return fewest
    let low = Math.max.apply(null, widths)
    let high = available
    while (high - low > 0.5) {
        const mid = (low + high) / 2
        if (greedy(widths, mid, spacing).length > fewest.length)
            low = mid
        else
            high = mid
    }
    return greedy(widths, high, spacing)
}

// How three groups (start, middle, end) share a bar:
// "row":   all on one line;
// "split": the middle on top, start and end side by side under it;
// "stack": each group on lines of its own.
function arrange(start, middle, end, available, gap) {
    if (available <= 0 || start + middle + end + gap * 4 <= available)
        return "row"
    return start + end + gap <= available ? "split" : "stack"
}
