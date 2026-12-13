/* Preserve Mermaid label sizes and keep wide graphs keyboard-scrollable. */
(() => {
    'use strict';

    const sizeDiagrams = () => {
        document.querySelectorAll('pre.mermaid > svg').forEach((svg) => {
            if (svg.dataset.lmqSized) return;
            const box = svg.viewBox.baseVal;
            if (!(box.width > 0 && box.height > 0)) return;
            svg.style.width = `${box.width}px`;
            svg.style.minWidth = `${box.width}px`;
            svg.style.height = `${box.height}px`;
            svg.dataset.lmqSized = 'true';
            const region = svg.parentElement;
            region.tabIndex = 0;
            region.setAttribute('role', 'region');
            const title = svg.querySelector('title[id]');
            if (title) {
                region.setAttribute('aria-labelledby', title.id);
            } else {
                region.setAttribute('aria-label', 'Diagram. Scroll to view the complete diagram.');
            }
        });
    };

    const start = () => {
        sizeDiagrams();
        new MutationObserver(sizeDiagrams).observe(document.body, { childList: true, subtree: true });
    };

    if (document.readyState === 'loading') {
        document.addEventListener('DOMContentLoaded', start, { once: true });
    } else {
        start();
    }
})();
