/* SPDX-License-Identifier: GPL-2.0-or-later */
#pragma once

// This adapter leaves the form's date and consent decisions in its own controls.
constexpr char kDesktopInput[] = R"SHUTTLE_JS(
(info => {
    'use strict';

    function keyboardClick(control) {
        if (!control) return;
        control.tabIndex = 0;
        if (control.tagName !== 'INPUT') control.setAttribute('role', 'button');
        control.addEventListener('keydown', event => {
            if (!event.isTrusted || event.repeat || !['Enter', ' '].includes(event.key)) return;
            event.preventDefault();
            control.click();
        });
    }

    window.addEventListener('DOMContentLoaded', () => {
        const birthDate = document.getElementById('date_of_birth');

        if (birthDate && typeof DatePicker === 'function' && typeof BScroll === 'function') {
            // On a Windows touch device BScroll's defaults disable the mouse.
            window.BScroll = new Proxy(BScroll, {
                construct(Scroll, [element, options]) {
                    return new Scroll(element, { ...options, disableMouse: false, disableTouch: false });
                },
            });

            // Browser click works for both mouse and touch. Retain the actual
            // listeners when DatePicker removes them during teardown.
            const taps = new WeakMap();
            DatePicker.prototype.tap = function (element, action) {
                if (!element) return;
                const previous = taps.get(element);
                if (previous) element.removeEventListener('click', previous);
                if (typeof action === 'function') {
                    element.addEventListener('click', action);
                    taps.set(element, action);
                } else {
                    taps.delete(element);
                }
            };

            const show = DatePicker.prototype.show;
            DatePicker.prototype.show = function () {
                if (document.querySelector('.datepicker-container')) return;
                show.call(this);
                const panel = document.querySelector('.datepicker-panel');
                if (!panel) return;

                const cancel = panel.querySelector('.datepicker-cancel');
                const confirm = panel.querySelector('.datepicker-confirm');
                keyboardClick(cancel);
                keyboardClick(confirm);
                panel.setAttribute('role', 'dialog');
                panel.setAttribute('aria-modal', 'true');
                panel.setAttribute('aria-labelledby', 'ag_title');
                const chinese = /^zh($|[-_])/i.test(document.documentElement.lang);
                const wheels = [this.scroll.YYYY, this.scroll.MM];
                const labels = chinese ? ['年份', '月份'] : ['Year', 'Month'];
                wheels.forEach((wheel, index) => {
                    const element = wheel.wrapper;
                    element.tabIndex = 0;
                    element.setAttribute('role', 'spinbutton');
                    element.setAttribute('aria-label', labels[index]);

                    function updateValue() {
                        const selected = wheel.items[wheel.getSelectedIndex()];
                        if (selected) element.setAttribute('aria-valuetext', selected.textContent.trim());
                    }

                    function move(step) {
                        const selected = wheel.getSelectedIndex();
                        const next = Math.max(0, Math.min(wheel.items.length - 1, selected + step));
                        if (next === selected) return;
                        wheel.wheelTo(next);
                        // The immediate scroll callback precedes BScroll's
                        // selectedIndex write. Refresh the form's Done state.
                        wheel.trigger('scrollEnd');
                    }

                    wheel.on('scrollEnd', updateValue);
                    updateValue();
                    element.addEventListener('keydown', event => {
                        if (!event.isTrusted || !['ArrowUp', 'ArrowDown'].includes(event.key)) return;
                        event.preventDefault();
                        move(event.key === 'ArrowUp' ? -1 : 1);
                    });
                    element.addEventListener('wheel', event => {
                        if (!event.isTrusted || event.ctrlKey || !event.deltaY) return;
                        event.preventDefault();
                        move(Math.sign(event.deltaY));
                    }, { passive: false });
                });
                panel.addEventListener('keydown', event => {
                    if (!event.isTrusted) return;
                    if (event.key === 'Escape') {
                        event.preventDefault();
                        cancel.click();
                    }
                    if (event.key === 'Tab') {
                        const controls = [...wheels.map(wheel => wheel.wrapper), cancel];
                        if (!confirm.classList.contains('no-display')) controls.push(confirm);
                        const current = controls.indexOf(document.activeElement);
                        const step = event.shiftKey ? -1 : 1;
                        const next = (current + step + controls.length) % controls.length;
                        event.preventDefault();
                        controls[next].focus();
                    }
                });
                wheels[0].wrapper.focus({ preventScroll: true });
            };

            const hide = DatePicker.prototype.hide;
            DatePicker.prototype.hide = function (cancelled) {
                hide.call(this, cancelled);
                birthDate.focus({ preventScroll: true });
            };
            keyboardClick(birthDate);
            birthDate.setAttribute('aria-haspopup', 'dialog');
        }

        document.querySelectorAll('.button[onclick]').forEach(keyboardClick);
        try {
            const language = JSON.parse(info)?.language;
            if (typeof language === 'string') document.documentElement.lang = language.replace('_', '-');
        } catch {
            // The form reports invalid configuration through its own protocol.
        }
        setUpConsentDialog({ args: { info } });
    }, { once: true });
})
)SHUTTLE_JS";
