'use strict';

const byId = id => document.getElementById(id);
const search = byId('q');
const protocol = byId('protocol');
const hours = byId('hours');
const assembly = byId('assembly');
const filtered = byId('filtered');
const limit = byId('limit');
const rows = byId('rows');
const statusLine = byId('status');
const notice = byId('notice');
const workspace = byId('workspace');
const pause = byId('pause');
const privacy = byId('privacy');
const mode = byId('mode');
let live = true;
let offset = 0;
let timer;
let active;
let lastPage;
let review;
let needsRefresh = true;
let unavailable = false;

function setStatus(text) {
    if (statusLine.textContent !== text) statusLine.textContent = text;
}

function showMode() {
    pause.textContent = live ? 'Pause live' : 'Resume live';
    const label = unavailable ? 'Unavailable' : live ? 'Live' : 'Paused';
    if (mode.textContent !== label) mode.textContent = label;
    if (unavailable) {
        mode.dataset.state = 'error';
        notice.textContent = live ? 'Check PDW and Message History. Retrying automatically.'
            : 'Check PDW and Message History, then select Refresh.';
        return;
    }
    mode.dataset.state = live ? 'live' : 'paused';
}

function cancel() {
    clearTimeout(timer);
    if (active) active.abort();
    active = null;
    byId('results').removeAttribute('aria-busy');
}

function clearPage() {
    lastPage = undefined;
    rows.replaceChildren();
    byId('history').hidden = true;
    byId('newer').disabled = true;
    byId('older').disabled = true;
    byId('updated').textContent = '';
    notice.hidden = true;
    notice.textContent = '';
}

function detail(cell, value, style) {
    if (!value) return;
    const line = document.createElement('span');
    line.className = style;
    line.textContent = value;
    cell.append(line);
}

function renderRow(event) {
    const row = document.createElement('tr');
    const received = row.insertCell();
    const timestamp = /^(\d{4}-\d\d-\d\d)T(\d\d:\d\d:\d\d)(?:\.\d+)?Z$/.exec(event.timestamp);
    if (timestamp) {
        detail(received, timestamp[2], 'time');
        detail(received, timestamp[1], 'minor');
    } else {
        received.textContent = event.timestamp;
    }
    const source = row.insertCell();
    detail(source, event.mode, 'protocol');
    detail(source, event.message_type, 'minor');
    const address = row.insertCell();
    detail(address, event.address, 'address');
    const alias = row.insertCell();
    detail(alias, event.address_name, 'name');
    detail(alias, event.agency, 'minor');
    const message = row.insertCell();
    if (event.filtered) detail(message, event.filter_label || 'Filtered', 'tag');
    if (event.fragmented) detail(message, 'Incomplete', 'tag incomplete');
    else if (event.assembled) detail(message, 'Joined', 'tag');
    detail(message, event.message || 'No stored text', event.message ? 'text' : 'minor');
    return row;
}

function display(data) {
    unavailable = false;
    const count = data.events.length;
    const signature = JSON.stringify(data.events);
    if (signature !== lastPage) {
        rows.replaceChildren(...data.events.map(renderRow));
        lastPage = signature;
    }
    byId('history').hidden = !count;
    notice.hidden = count !== 0;
    if (!count) {
        notice.textContent = search.value || protocol.value || hours.value || assembly.value || filtered.checked
            ? 'No matching messages. Change your search or clear the filters.'
            : 'No messages yet. Check that Message History is enabled in PDW.';
    }
    byId('newer').disabled = offset === 0;
    byId('older').disabled = offset + count >= data.total || offset + Number(limit.value) > 100000000;
    const range = count ? `${offset + 1}\u2013${offset + count} of ` : '';
    setStatus(`${range}${data.total.toLocaleString()} ${data.total === 1 ? 'message' : 'messages'}`);
    byId('updated').textContent = `Updated ${new Date().toLocaleTimeString()}`;
    showMode();
}

async function load() {
    cancel();
    if (document.hidden || workspace.hidden) return;
    const controller = new AbortController();
    active = controller;
    const deadline = setTimeout(() => controller.abort(), 8000);
    byId('results').setAttribute('aria-busy', 'true');
    try {
        const requestedReview = live || !review ? 'start' : review;
        const params = new URLSearchParams({ limit: limit.value, offset, q: search.value, review: requestedReview,
            protocol: protocol.value, hours: hours.value, assembly: assembly.value, filtered: filtered.checked ? '1' : '0' });
        const response = await fetch('/api/v1/messages?' + params, {
            signal: controller.signal, cache: 'no-store', redirect: 'error'
        });
        if (!response.ok) throw Error();
        const data = await response.json();
        if (active !== controller) return;
        if (data.version !== 1 || data.error !== undefined || data.offset !== offset ||
            typeof data.review !== 'string' || !/^\d{1,19}\.\d{1,20}\.\d{1,20}$/.test(data.review) ||
            (requestedReview !== 'start' && data.review !== requestedReview) ||
            !Number.isSafeInteger(data.total) || data.total < 0 || !Array.isArray(data.events) ||
            data.events.length !== Math.max(0, Math.min(Number(limit.value), data.total - offset))) throw Error();
        if (offset && !data.events.length && offset >= data.total) {
            firstPage();
            return;
        }
        review = data.review;
        display(data);
        needsRefresh = false;
    } catch {
        if (active !== controller) return;
        clearPage();
        unavailable = true;
        showMode();
        setStatus('Archive unavailable');
        notice.hidden = false;
    } finally {
        clearTimeout(deadline);
        if (active === controller) {
            active = null;
            byId('results').removeAttribute('aria-busy');
            if (live) timer = setTimeout(load, 3000);
        }
    }
}

function changePage(nextOffset, delay = 0, keepReview = false) {
    cancel();
    if (!keepReview) review = undefined;
    unavailable = false;
    showMode();
    offset = nextOffset;
    clearPage();
    needsRefresh = true;
    setStatus('Loading messages...');
    timer = setTimeout(load, delay);
}

function firstPage() {
    changePage(0);
}

function browse(direction) {
    live = false;
    changePage(Math.max(0, offset + direction * Number(limit.value)), 0, true);
    byId('results').focus({ preventScroll: true });
}

search.addEventListener('input', () => changePage(0, 250));
protocol.addEventListener('change', firstPage);
hours.addEventListener('change', firstPage);
assembly.addEventListener('change', firstPage);
filtered.addEventListener('change', firstPage);
limit.addEventListener('change', firstPage);
byId('clear').addEventListener('click', () => {
    search.value = '';
    protocol.value = '';
    hours.value = '';
    assembly.value = '';
    filtered.checked = false;
    search.focus();
    firstPage();
});
byId('newer').addEventListener('click', () => browse(-1));
byId('older').addEventListener('click', () => browse(1));
byId('refresh').addEventListener('click', firstPage);
pause.addEventListener('click', () => {
    live = !live;
    showMode();
    if (live) firstPage();
    else if (!needsRefresh) cancel();
});
privacy.addEventListener('click', () => {
    workspace.hidden = !workspace.hidden;
    byId('skip').hidden = workspace.hidden;
    byId('cover').hidden = !workspace.hidden;
    privacy.textContent = workspace.hidden ? 'Show screen' : 'Hide screen';
    if (workspace.hidden) {
        cancel();
        clearPage();
        setStatus('');
    } else changePage(offset, 0, true);
});
document.addEventListener('focusin', event => {
    const control = event.target;
    if (!control.matches(':is(a, input, select, button):focus-visible')) return;
    const rect = control.getBoundingClientRect();
    if (rect.top < 6 || rect.bottom > innerHeight - 6) control.scrollIntoView({ block: 'nearest' });
});
document.addEventListener('visibilitychange', () => {
    if (document.hidden) cancel();
    else if (!workspace.hidden && (live || needsRefresh)) load();
});
load();
