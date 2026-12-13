/* Make wide SVG figures scrollable with a keyboard. */
(() => {
    'use strict';

    const figures = document.querySelectorAll('figure.lwmq-diagram');
    if (!figures.length) return;

    const update = (figure) => {
        if (figure.scrollWidth > figure.clientWidth) {
            figure.tabIndex = 0;
        } else {
            figure.removeAttribute('tabindex');
        }
    };

    const observer = new ResizeObserver((entries) => {
        entries.forEach(({ target }) => update(target));
    });

    figures.forEach((figure) => {
        const image = figure.querySelector('img');
        if (!image) return;
        observer.observe(figure);
        image.addEventListener('load', () => update(figure), { once: true });
        update(figure);
    });
})();
