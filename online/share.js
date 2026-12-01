const output = document.querySelector("output");
const upload = document.querySelector("#upload");
function rememberPilot(name) {
    try { localStorage.setItem("terra-pilot", name); } catch {}
}
if (upload) {
    const pilot = upload.elements.pilot;
    const pick = names => names[Math.floor(Math.random() * names.length)];
    const generated = pick(["Admiral", "Captain", "Cosmic", "Turbo", "Wobbly", "Major", "Sneaky", "Orbital"]) +
        " " + pick(["Waffle", "Turnip", "Crouton", "Noodle", "Pickle", "Muffin", "Teapot", "Pudding"]);
    let saved = "";
    try { saved = localStorage.getItem("terra-pilot") || ""; } catch {}
    pilot.value = /^[A-Za-z0-9 ._-]{1,20}$/.test(saved) && saved.trim() ? saved : generated;
    rememberPilot(pilot.value);
    const update = () => {
        const ranked = upload.elements.ranked.checked;
        pilot.disabled = !ranked;
        document.querySelector("#pilot-label").hidden = !ranked;
    };
    const save = () => {
        pilot.value = pilot.value.trim() || generated;
        if (pilot.validity.valid) rememberPilot(pilot.value);
    };
    pilot.addEventListener("change", save);
    upload.elements.ranked.addEventListener("change", update);
    upload.addEventListener("submit", save);
    update();
}
upload?.addEventListener("submit", async event => {
    event.preventDefault();
    const form = event.currentTarget;
    const button = form.querySelector("button");
    button.disabled = true;
    output.textContent = "Uploading replay…";
    try {
        const file = form.elements.tape.files[0];
        const result = await fetch("/api/replays", {method: "POST", body: file,
            headers: {"Content-Type": "application/octet-stream", "X-Terra-Pilot": form.elements.ranked.checked ? form.elements.pilot.value.trim() : ""}});
        const id = await result.text();
        if (!result.ok || !/^[a-f0-9]{32}$/.test(id)) throw Error(result.status === 429 ? "Too many uploads. Try again shortly." : id.slice(0, 180));
        location.assign("/r/" + id);
    } catch (error) {
        output.textContent = error.message || "Upload failed. Please try again.";
        button.disabled = false;
    }
});
document.querySelector("#copy")?.addEventListener("click", async () => {
    try { await navigator.clipboard.writeText(location.origin + location.pathname); output.textContent = "Link copied."; }
    catch { output.textContent = location.origin + location.pathname; }
});
