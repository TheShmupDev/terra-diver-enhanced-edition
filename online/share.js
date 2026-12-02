const output = document.querySelector("output");
const upload = document.querySelector("#upload");
if (upload) {
    const pilot = upload.elements.pilot;
    const remember = upload.elements.remember;
    upload.querySelector('button[type="submit"]').disabled = false;
    const pick = names => names[Math.floor(Math.random() * names.length)];
    const suggest = () => pick(["Cosmic", "Lunar", "Orbital", "Solar", "Turbo", "Silver", "Amber", "Nova",
        "Neon", "Crimson", "Golden", "Copper", "Stray", "Polar", "Lucky", "Silent"]) + " " +
        pick(["Comet", "Falcon", "Kestrel", "Wasp", "Heron", "Sparrow", "Badger", "Mantis",
            "Lynx", "Kite", "Raven", "Finch", "Orca", "Gecko", "Moth", "Swift"]) + (1000 + Math.floor(Math.random() * 9000));
    const reroll = document.querySelector("#suggest-pilot");
    let generated = suggest();
    pilot.value = generated;
    const update = () => {
        const ranked = upload.elements.ranked.checked;
        pilot.disabled = !ranked;
        upload.elements.score.disabled = !ranked;
        document.querySelector('#score-label').hidden = !ranked;
        reroll.hidden = !ranked;
        document.querySelector("#pilot-label").hidden = !ranked;
        document.querySelector("#remember-label").hidden = !ranked;
    };
    const save = () => {
        pilot.value = pilot.value.trim() || generated;
        if (upload.elements.ranked.checked && remember.checked && pilot.validity.valid) {
            try { localStorage.setItem("terra-pilot", pilot.value); } catch {}
        }
    };
    reroll.addEventListener("click", () => {
        generated = suggest();
        pilot.value = generated;
        save();
    });
    remember.addEventListener("change", () => {
        try {
            if (remember.checked) {
                const saved = localStorage.getItem("terra-pilot") || "";
                if (pilot.value === generated && /^[A-Za-z0-9 ._-]{1,20}$/.test(saved) && saved.trim()) pilot.value = saved;
                save();
            } else {
                localStorage.removeItem("terra-pilot");
            }
        } catch {}
    });
    pilot.addEventListener("change", save);
    upload.elements.ranked.addEventListener("change", update);
    upload.addEventListener("submit", save);
    update();
}
upload?.addEventListener("submit", async event => {
    event.preventDefault();
    const form = event.currentTarget;
    const button = form.querySelector('button[type="submit"]');
    button.disabled = true;
    output.textContent = "Uploading replay…";
    try {
        const file = form.elements.tape.files[0];
        const headers = {"Content-Type": "application/octet-stream", "X-Terra-Pilot": form.elements.ranked.checked ? form.elements.pilot.value.trim() : ""};
        if (form.elements.ranked.checked && form.elements.score.value)
            headers["X-Terra-Reported-Score"] = String(form.elements.score.valueAsNumber);
        const result = await fetch("/api/replays", {method: "POST", body: file, headers});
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
const forgetPilot = document.querySelector("#forget-pilot");
if (forgetPilot) {
    forgetPilot.hidden = false;
    forgetPilot.addEventListener("click", () => {
        try {
            localStorage.removeItem("terra-pilot");
            output.textContent = "The saved pilot name has been cleared for this site.";
        } catch {
            output.textContent = "Your browser blocked storage access. You can clear this site’s data in your browser settings.";
        }
    });
}
