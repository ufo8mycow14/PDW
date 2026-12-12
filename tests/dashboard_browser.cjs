const assert = require('node:assert/strict');
const { spawn } = require('node:child_process');
const { once } = require('node:events');
const path = require('node:path');
const { createInterface } = require('node:readline');
const { createRequire } = require('node:module');
const { chromium } = createRequire(process.env.NODE_PATH ? process.execPath : __filename)('playwright');

function fixture(index) {
    const examples = [
        ['FLEX-A', 'North Station', 'Training group', 'Radio check complete. All test channels are clear.'],
        ['POCSAG-1200', 'Workshop', 'Engineering', 'Equipment test scheduled for the afternoon shift.'],
        ['ERMES', 'West Station', 'Training group', ''],
        ['ACARS', 'Test flight', 'Simulator', 'Simulator paused. Waiting for the next exercise.'],
        ['MOBITEX', 'Operations', 'Training group', 'Exercise log saved.']
    ];
    const [mode, name, agency, message] = examples[index % examples.length];
    return {
        timestamp: new Date(Date.UTC(2026, 11, 12, 4, 18, 25) - index * 68000).toISOString(),
        mode, address: String(9000000 + index), address_name: name, agency, message,
        message_type: 'ALPHA', filtered: index % 4 === 0, filter_label: 'Training', assembled: index === 1, fragmented: index === 2
    };
}

async function checkLayout(page, width, colorScheme) {
    await page.emulateMedia({ colorScheme, reducedMotion: 'reduce' });
    await page.setViewportSize({ width, height: 850 });
    const result = await page.evaluate(() => {
        const luminance = color => color.match(/[\d.]+/g).slice(0, 3).reduce((sum, value, index) => {
            const linear = Number(value) / 255;
            const channel = linear <= .04045 ? linear / 12.92 : ((linear + .055) / 1.055) ** 2.4;
            return sum + channel * [.2126, .7152, .0722][index];
        }, 0);
        const ratios = [];
        const clipped = [];
        for (const node of document.querySelectorAll('button, input, select, label, h1, p, td, th, span, a, strong')) {
            if (!node.getClientRects().length || node.closest('thead') && innerWidth <= 896) continue;
            if (node.clientWidth && node.scrollWidth > node.clientWidth + 1) clipped.push(node.id || node.tagName);
            let backdrop = node;
            while (backdrop && getComputedStyle(backdrop).backgroundColor === 'rgba(0, 0, 0, 0)') backdrop = backdrop.parentElement;
            if (backdrop && node.type !== 'checkbox') {
                const ink = luminance(getComputedStyle(node).color);
                const background = luminance(getComputedStyle(backdrop).backgroundColor);
                ratios.push((Math.max(ink, background) + .05) / (Math.min(ink, background) + .05));
            }
        }
        return { minimum: Math.min(...ratios), clipped, overflow: document.documentElement.scrollWidth - innerWidth };
    });
    console.log(width, colorScheme, result);
    assert.equal(result.overflow, 0);
    assert.deepEqual(result.clipped, []);
    assert.ok(result.minimum >= 7 && Number.isFinite(result.minimum));
    if (process.env.PDW_SCREENSHOTS === '1') {
        await page.screenshot({ path: path.resolve(__dirname, `../out/dashboard-${colorScheme}-${width}.png`) });
    }
}

async function checkCompactKeyboard(page) {
    if (page.viewportSize()) await page.setViewportSize({ width: 320, height: 200 });
    await page.emulateMedia({ forcedColors: 'active', reducedMotion: 'reduce' });
    await page.locator('.skip').focus();
    await page.keyboard.press('Enter');
    assert.equal(await page.evaluate(() => document.activeElement.id), 'results');
    await page.locator('.skip').focus();
    for (const expected of ['privacy', 'pause', 'refresh', 'q', 'protocol', 'hours', 'assembly', 'filtered', 'clear', 'limit', 'older']) {
        await page.keyboard.press('Tab');
        const focus = await page.evaluate(() => {
            const control = document.activeElement;
            const rect = control.getBoundingClientRect();
            const style = getComputedStyle(control);
            const target = control.type === 'checkbox' ? control.closest('label') : control;
            return { id: control.id, inView: rect.top >= 0 && rect.bottom <= innerHeight && rect.left >= 0 && rect.right <= innerWidth,
                outlined: style.outlineStyle !== 'none' && parseFloat(style.outlineWidth) >= 2,
                sized: target.offsetWidth >= 44 && target.offsetHeight >= 44 };
        });
        assert.deepEqual(focus, { id: expected, inView: true, outlined: true, sized: true });
    }
    assert.equal(await page.evaluate(() => document.documentElement.scrollWidth), 320);
    await page.emulateMedia({ forcedColors: 'none' });
}

async function checkChromeZoom(origin) {
    const context = await chromium.launchPersistentContext('', {
        executablePath: process.env.PDW_BROWSER, viewport: null,
        args: ['--window-size=1296,895', '--force-device-scale-factor=1']
    });
    try {
        context.setDefaultTimeout(5000);
        const settings = context.pages()[0];
        await settings.goto('chrome://settings/appearance');
        await settings.locator('#zoomLevel').selectOption('4');
        const page = await context.newPage();
        const message = 'W'.repeat(4095);
        const events = Array.from({ length: 50 }, (_, index) => fixture(index));
        events[0].message = message;
        await page.route('**/api/v1/messages?*', route => route.fulfill({
            json: { version: 1, total: 56, offset: 0, review: '56.123.134000000000000000', events }
        }));
        await page.goto(origin);
        await page.getByText(message, { exact: true }).waitFor();
        assert.deepEqual(await page.evaluate(() => [innerWidth, innerHeight, devicePixelRatio, visualViewport.scale]),
            [320, 200, 4, 1]);
        await checkCompactKeyboard(page);
        await page.emulateMedia({ forcedColors: 'active' });
        await page.locator('#pause').click();
        assert.equal(await page.locator('#mode').innerText(), 'Paused');
        const reload = page.waitForRequest(request => new URL(request.url()).searchParams.get('protocol') === 'FLEX');
        await page.locator('#protocol').selectOption('FLEX');
        await reload;
        assert.equal(await page.evaluate(() => document.documentElement.scrollWidth), 320);
        await page.locator('#privacy').click();
        assert.equal(await page.getByRole('table').count(), 0);
        assert.equal(await page.locator('#rows tr').count(), 0);
        await page.getByRole('button', { name: 'Show screen' }).click();
        await page.getByText(message, { exact: true }).waitFor();
        assert.equal(await page.locator('#protocol').inputValue(), 'FLEX');
        console.log('400% Chrome zoom, forced colours, 4095-character message and keyboard controls passed');
    } finally {
        await context.close();
    }
}

async function checkIncomingMessages(browser, origin) {
    const page = await browser.newPage({ viewport: { width: 390, height: 740 } });
    page.setDefaultTimeout(5000);
    const original = Array.from({ length: 56 }, (_, index) => fixture(index));
    const latest = [fixture(100), fixture(101), ...original];
    const firstReview = '56.3278.134000000000000000';
    const secondReview = '58.9812.134000000010000000';
    const requests = [];
    let arrived = false;
    let replaced = false;
    await page.route('**/api/v1/messages?*', async route => {
        const params = new URL(route.request().url()).searchParams;
        const offset = Number(params.get('offset'));
        const review = params.get('review');
        requests.push(review);
        const pinned = !arrived || (!replaced && review === firstReview);
        const archive = pinned ? original : latest;
        await route.fulfill({ json: {
            version: 1, offset, total: archive.length, review: pinned ? firstReview : secondReview,
            events: archive.slice(offset, offset + Number(params.get('limit')))
        } });
    });
    try {
        await page.goto(origin);
        const addresses = page.locator('#rows .address');
        await addresses.nth(49).waitFor();
        await page.locator('#pause').click();
        const firstPage = await addresses.allTextContents();
        arrived = true;
        await page.locator('#older').click();
        await addresses.first().waitFor();
        assert.deepEqual([...firstPage, ...await addresses.allTextContents()], original.map(event => event.address),
            'Arrivals must not repeat or skip messages between pages');
        assert.equal(requests.at(-1), firstReview);
        await page.locator('#privacy').click();
        await page.locator('#privacy').click();
        await addresses.first().waitFor();
        assert.equal(requests.at(-1), firstReview);
        await page.locator('#newer').click();
        await addresses.nth(49).waitFor();
        assert.deepEqual(await addresses.allTextContents(), firstPage);
        replaced = true;
        await page.locator('#older').click();
        await page.getByText('Archive unavailable', { exact: true }).waitFor();
        assert.equal(await addresses.count(), 0, 'A mismatched review must not show unrelated rows');
        assert.equal(await page.locator('#older').isDisabled(), true);
        await page.locator('#refresh').click();
        await page.locator('#rows tr').first().getByText('9000100').waitFor();
        assert.equal(requests.at(-1), 'start');
        await page.locator('#older').click();
        await addresses.first().waitFor();
        assert.equal(requests.at(-1), secondReview);
        await page.locator('#pause').click();
        await page.locator('#rows tr').first().getByText('9000100').waitFor();
        assert.equal(requests.at(-1), 'start');
        console.log('Stable history: 56 exact rows across two pages, then 58 on refresh');
    } finally {
        await page.close();
    }
}

async function check(browser, origin) {
    const page = await browser.newPage({ viewport: { width: 1366, height: 820 } });
    page.setDefaultTimeout(5000);
    const errors = [];
    const requests = [];
    page.on('pageerror', error => errors.push(error.message));
    page.on('request', request => {
        const url = new URL(request.url());
        if (url.origin !== origin || request.method() !== 'GET') errors.push('Unexpected network request');
        if (url.pathname === '/api/v1/messages') requests.push(url.searchParams);
    });
    await page.goto(origin);
    await page.getByText(/No messages yet/).waitFor();
    await page.route('**/api/v1/messages?*', route => route.fulfill({
        json: { version: 1, total: 0, error: 'synthetic failure', events: [] }
    }));
    await page.locator('#refresh').click();
    await page.getByText(/archive unavailable/i).first().waitFor();
    assert.doesNotMatch(await page.locator('body').innerText(), /synthetic failure/);
    await page.locator('#pause').click();
    await page.getByText(/then select Refresh/).waitFor();
    assert.equal(await page.locator('#mode').innerText(), 'Unavailable');
    await page.unroute('**/api/v1/messages?*');
    let total = 56;
    let release;
    const delayed = new Promise(resolve => { release = resolve; });
    await page.route('**/api/v1/messages?*', async route => {
        const params = new URL(route.request().url()).searchParams;
        const offset = Number(params.get('offset'));
        const query = params.get('q');
        const count = query === 'empty' ? 0 : query ? 1 : total;
        const events = Array.from({ length: Math.min(Number(params.get('limit')), count - offset) },
            (_, index) => fixture(index + offset));
        if (query === 'slow') await delayed;
        if (query && events.length) events[0].message = query;
        await route.fulfill({ json: { version: 1, total: count, offset, review: '56.123.134000000000000000', events } });
    });
    const first = page.locator('#rows tr').first();
    const search = page.getByRole('searchbox', { name: 'Search' });
    await page.locator('#pause').click();
    await first.getByText('North Station').waitFor();
    await checkCompactKeyboard(page);
    assert.equal(await page.locator('#rows tr').count(), 50);
    await page.locator('#rows tr').nth(1).getByText('Joined', { exact: true }).waitFor();
    await page.locator('#rows tr').nth(2).getByText('Incomplete', { exact: true }).waitFor();
    for (const width of [1366, 1185, 1024, 897, 768, 609, 375, 320]) {
        for (const theme of ['light', 'dark']) await checkLayout(page, width, theme);
        assert.equal(await page.getByRole('table').getByRole('columnheader').count(), 5);
        assert.equal(await first.getByRole('cell').count(), 5);
    }
    total = 501;
    await page.locator('#limit').selectOption('500');
    await page.locator('#rows tr').nth(499).getByText('9000499').waitFor();
    assert.ok(await page.locator('#older').isEnabled());
    total = 56;
    await page.locator('#limit').selectOption('50');
    await page.locator('#rows tr').nth(49).waitFor();
    await page.locator('#older').click();
    await first.getByText('9000050').waitFor();
    assert.equal(await page.evaluate(() => document.activeElement.id), 'results');
    assert.equal(await page.locator('#rows tr').count(), 6);
    assert.equal(await page.locator('#mode').innerText(), 'Paused');
    assert.ok(await page.locator('#older').isDisabled());
    const pausedCount = requests.length;
    await page.waitForTimeout(3250);
    assert.equal(requests.length, pausedCount);
    total = 2;
    await page.locator('#refresh').click();
    await first.getByText('9000000').waitFor();
    assert.equal(requests.at(-1).get('offset'), '0');
    total = 56;
    await page.locator('#limit').selectOption('25');
    await page.locator('#rows tr').nth(24).waitFor();
    await page.locator('#older').click();
    await first.getByText('9000025').waitFor();
    await page.locator('#newer').click();
    await first.getByText('9000000').waitFor();
    await page.locator('#protocol').selectOption('FLEX');
    await page.getByLabel('Assembly').selectOption('incomplete');
    await page.getByRole('combobox', { name: 'Received' }).selectOption('24');
    await page.locator('#filtered').check();
    const slow = page.waitForRequest(request => new URL(request.url()).searchParams.get('q') === 'slow');
    await search.fill('slow');
    await slow;
    const literal = '<b>sample & test</b> ' + 'W'.repeat(100);
    await search.fill(literal);
    await first.getByText(literal).waitFor();
    release();
    assert.equal(await first.locator('b').count(), 0);
    assert.equal(requests.at(-1).get('protocol'), 'FLEX');
    assert.equal(requests.at(-1).get('assembly'), 'incomplete');
    assert.equal(requests.at(-1).get('hours'), '24');
    assert.equal(requests.at(-1).get('filtered'), '1');
    assert.equal(await page.evaluate(() => document.documentElement.scrollWidth), 320);
    await search.fill('empty');
    await page.getByText(/No matching messages/).waitFor();
    await page.locator('#clear').click();
    await first.getByText('9000000').waitFor();
    assert.equal(await search.inputValue(), '');
    assert.equal(await page.locator('#protocol').inputValue(), '');
    assert.equal(await page.locator('#assembly').inputValue(), '');
    assert.equal(await page.locator('#hours').inputValue(), '');
    assert.equal(await page.locator('#filtered').isChecked(), false);
    assert.equal(await page.evaluate(() => document.activeElement.id), 'q');
    await page.keyboard.press('Tab');
    assert.equal(await page.evaluate(() => document.activeElement.id), 'protocol');
    assert.equal(await page.evaluate(() => getComputedStyle(document.activeElement).outlineStyle), 'solid');
    await page.locator('#pause').click();
    await first.getByText('9000000').waitFor();
    await page.waitForRequest('**/api/v1/messages?*');
    await page.evaluate(() => {
        Object.defineProperty(document, 'hidden', { configurable: true, value: true });
        document.dispatchEvent(new Event('visibilitychange'));
    });
    const backgroundCount = requests.length;
    await page.waitForTimeout(3250);
    assert.equal(requests.length, backgroundCount);
    const foreground = page.waitForRequest('**/api/v1/messages?*');
    await page.evaluate(() => {
        delete document.hidden;
        document.dispatchEvent(new Event('visibilitychange'));
    });
    await foreground;
    await page.locator('#privacy').focus();
    await page.keyboard.press('Enter');
    assert.ok(await page.locator('#workspace').isHidden());
    assert.equal(await page.getByRole('link', { name: 'Skip to messages' }).count(), 0);
    assert.equal(await page.getByRole('table').count(), 0);
    assert.equal(await page.getByRole('searchbox').count(), 0);
    assert.equal(await page.getByRole('button', { name: 'Show screen' }).count(), 1);
    assert.equal(await page.locator('#rows tr').count(), 0);
    const hiddenCount = requests.length;
    await page.waitForTimeout(3250);
    assert.equal(requests.length, hiddenCount);
    await page.keyboard.press('Enter');
    await first.getByText('9000000').waitFor();
    await page.emulateMedia({ forcedColors: 'active' });
    assert.equal(await page.getByRole('link', { name: 'Skip to messages' }).count(), 1);
    assert.equal(await page.locator('#mode').getAttribute('role'), 'status');
    await page.getByRole('button', { name: 'Pause live' }).click();
    assert.equal(await page.locator('#mode').innerText(), 'Paused');
    assert.deepEqual(errors, []);
    console.log('Dashboard browser checks passed');
}

async function run() {
    const server = spawn(path.resolve(process.argv[2]), ['--serve-fixture'], {
        stdio: ['pipe', 'pipe', 'inherit'], windowsHide: true
    });
    const lines = createInterface({ input: server.stdout });
    const exited = once(server, 'exit');
    const limit = setTimeout(() => server.kill(), 60000);
    let browser;
    try {
        const [port] = await Promise.race([once(lines, 'line'), exited.then(() => [])]);
        assert.match(port, /^49\d{3}$/);
        browser = await chromium.launch({ executablePath: process.env.PDW_BROWSER });
        const origin = `http://127.0.0.1:${port}`;
        await checkIncomingMessages(browser, origin);
        if (process.env.PDW_CHROME_ZOOM === '1') await checkChromeZoom(origin);
        await check(browser, origin);
    } finally {
        server.stdin.end();
        if (browser) await browser.close();
        const [code] = await exited;
        clearTimeout(limit);
        assert.equal(code, 0);
    }
}

run().catch(error => {
    console.error(error);
    process.exitCode = 1;
});
