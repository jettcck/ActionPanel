(() => {
    'use strict';
    const file = document.getElementById('path');
    if (location.protocol === 'file:') {
        let name = location.pathname;
        try { name = decodeURIComponent(name); } catch { /* Keep malformed escapes as text. */ }
        if (/^\/[a-z]:\//i.test(name)) name = name.slice(1).replaceAll('/', '\\');
        if (location.hostname) name = '//' + location.hostname + name;
        file.textContent = 'Log文件路径：' + name;
        const tools = document.getElementById('file-tools');
        const marker = document.querySelector('meta[name="actionpanel-log"]');
        if (tools && marker) {
            // A renamed or exported copy is only a viewer. The commands
            // belong to the original file in the profile's log folder.
            const source = marker.content.split('/')[1];
            const parts = name.split(/[\\/]/);
            tools.hidden = parts.at(-2) !== 'debug-logs' || parts.at(-1) !== source;
        }
    }
    const root = document.querySelector('main');
    const steps = [...root.querySelectorAll('.step')];
    const filter = document.getElementById('filter');
    const count = document.getElementById('count');
    const previous = new Map();
    document.getElementById('collapse').onclick = () => steps.forEach(step => step.open = false);
    document.getElementById('expand').onclick = () => steps.forEach(step => step.open = true);

    root.addEventListener('click', event => {
        if (event.target.matches('.rail')) event.preventDefault();
    });
    root.addEventListener('dblclick', event => {
        if (!event.target.matches('.rail')) return;
        event.preventDefault();
        const step = event.target.closest('.step');
        step.open = false;
        step.querySelector('summary').focus({preventScroll: true});
        step.scrollIntoView({block: 'nearest'});
    });

    // Match each step once. Show its ancestors for context without counting them as hits.
    filter.oninput = () => {
        const query = filter.value.trim().toLowerCase();
        if (!query) {
            for (const [details, open] of previous) details.open = open;
            previous.clear();
            steps.forEach(step => step.hidden = false);
            root.querySelectorAll('.branch,.group').forEach(group => group.hidden = false);
            count.textContent = '';
            return;
        }
        if (!previous.size) root.querySelectorAll('details').forEach(d => previous.set(d, d.open));
        let matches = 0;
        const visible = new Set();
        for (let i = steps.length - 1; i >= 0; --i) {
            const step = steps[i];
            const info = step.querySelector(':scope > .info');
            const snapshots = info.querySelector('.snapshots');
            if (snapshots) snapshots.open = snapshots.textContent.toLowerCase().includes(query);
            const own = step.querySelector(':scope > summary').textContent + ' ' +
                        step.dataset.location + ' ' + info.textContent;
            const hit = own.toLowerCase().includes(query) ||
                [...info.querySelectorAll('.expression')].some(item => item.title.toLowerCase().includes(query));
            if (hit) ++matches;
            step.hidden = !hit && !visible.has(step);
            step.open = !step.hidden;
            if (!step.hidden) visible.add(step.parentElement.closest('.step'));
        }
        for (const branch of root.querySelectorAll('.branch')) {
            branch.hidden = !branch.querySelector(':scope > .step:not([hidden])');
            const label = branch.previousElementSibling;
            if (label && label.matches('.group')) label.hidden = branch.hidden;
        }
        count.textContent = '匹配 ' + matches + ' / ' + steps.length;
    };
    filter.onkeydown = event => {
        if (event.key === 'Escape') {
            filter.value = '';
            filter.oninput();
        }
    };
})();
