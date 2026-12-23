/** Whether there is anything to lose. */
export const worthKeeping = (d) => !!d && (d.picked || d.note.trim() !== "" || d.better.trim() !== "");
export function readDraft(saved) {
    try {
        const d = JSON.parse(saved ?? "null");
        const texts = d && [d.topic, d.note, d.better, d.shot, d.at].every((v) => typeof v === "string");
        return texts && (d.line === null || typeof d.line?.text === "string") && worthKeeping(d) ? d : null;
    }
    catch {
        return null;
    }
}
/** Saves it; without the picture where there is no room for it. */
export function writeDraft(d, set) {
    if (!worthKeeping(d))
        set("");
    else if (!set(JSON.stringify(d)))
        set(JSON.stringify({ ...d, shot: "" }));
}
/**
 * The line as the conversation has it now. Ids start again when a simulator
 * does, so one with other words is another line: then only the words are left.
 */
export function lineNow(line, find) {
    if (!line)
        return null;
    const now = find(line.id);
    return now && now.role === line.role && now.text === line.text ? now : { ...line, id: "" };
}
export const sameLine = (a, b) => a === b || (!!a && !!b && a.id === b.id && a.text === b.text);
