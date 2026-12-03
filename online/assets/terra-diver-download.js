(() => {
    const picker = document.querySelector('.platform-download');
    if (!picker || picker.querySelector(':checked')) return;

    const {userAgentData, userAgent, platform, maxTouchPoints} = navigator;
    const device = [userAgentData?.platform, platform, userAgent].join(' ');
    // Android often reports Linux, and iPadOS in desktop mode reports a Mac.
    if (userAgentData?.mobile || /android|iphone|ipad|ipod|mobile|cros|chrome os/i.test(device) ||
        (/mac/i.test(device) && maxTouchPoints > 1)) return;

    for (const hint of [userAgentData?.platform, platform, userAgent]) {
        if (!hint) continue;
        let os;
        if (/^(win32|win64|windows)/i.test(hint) || /\bWindows NT\b/i.test(hint)) os = 'windows';
        else if (/\bmac(intosh|intel|ppc|68k|os| os)/i.test(hint)) os = 'macos';
        else if (/\blinux\b/i.test(hint) && !/aarch64|arm|i[3-6]86/i.test(device)) os = 'linux';
        if (os) {
            picker.querySelector('input[value="' + os + '"]').checked = true;
            return;
        }
    }
})();
