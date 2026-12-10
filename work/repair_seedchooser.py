"""ѡ�����棺��ȫ������ֲ������ѡ���ص����Ӱ���

�� ``WorldMapScreen``���� Lead �����������ڣ���
``SeedChooserScreen(app, world_id, level_index, slots)`` ���죻
Ҳ���� ``app.switch("seedchooser")``����ʱ�� ``app.pending_level`` ȡ�ؿ�����
"""
from __future__ import annotations

import math

import pygame

from .base import Screen
from . import widgets as ui

WIN_W, WIN_H = 1280, 720

COLS = 7
CARD_W, CARD_H = 162, 132
GAP_X, GAP_Y = 12, 12
GRID_X = (WIN_W - (COLS * CARD_W + (COLS - 1) * GAP_X)) // 2
GRID_Y = 146
VIEW_BOTTOM = WIN_H - 108
VIEW_H = VIEW_BOTTOM - GRID_Y

#: ռλͼ����ɫ����ֲ�� id �ȶ�ȡɫ������ hash() �������
_PLACEHOLDER_COLORS = [
    (94, 150, 82), (110, 168, 96), (82, 138, 74), (126, 176, 92),
    (74, 132, 108), (98, 162, 132), (150, 168, 82), (118, 154, 76),
]


def _font(app, size, bold=False):
    try:
        return app.font(size, bold)
    except Exception:
        try:
            return app.assets.font(size, bold)
        except Exception:
            return pygame.font.Font(None, int(size))


def _plant_attr(plant, name, default=None):
    return getattr(plant, name, default)


class SeedChooserScreen(Screen):
    name = "seedchooser"

    def __init__(self, app, world_id=None, level_index=0, slots=None):
        super().__init__(app)

        pending = getattr(app, "pending_level", None)
        if world_id is None and isinstance(pending, (tuple, list)) and len(pending) >= 2:
            world_id, level_index = pending[0], pending[1]
        self.world_id = str(world_id or "frontyard")
        try:
            self.level_index = max(0, int(level_index))
        except (TypeError, ValueError):
            self.level_index = 0

        self.world = None
        self.level = None
        self.world_name = self.world_id
        self.level_title = f"�� {self.level_index + 1} ��"
        self.available = []
        self.selected = []
        self.scroll = 0.0
        self.max_scroll = 0.0
        self.slots = 6
        self._fonts = {}
        self._bg = None
        self.toast = ui.Toast(app)

        self.btn_back = ui.Button(
            app, (24, 22, 110, 46), "����", on_click=self._back,
            style="cream", font_size=18)
        self.btn_start = ui.Button(
            app, (WIN_W - 244, WIN_H - 86, 204, 58), "��ʼ",
            on_click=self._start, style="green", font_size=24)
        self.btn_start.set_enabled(False)

        self._load_data()
        self.slots = self._resolve_slots(slots)
        self._update_max_scroll()

    # ------------------------------------------------------------ ����
    def _load_data(self):
        data = getattr(self.app, "data", None)
        try:
            if data is not None:
                self.world = data.world(self.world_id)
                self.level = data.level(self.world_id, self.level_index)
        except Exception:
            self.world = None
            self.level = None
        self.world_name = str(
            getattr(self.world, "name_zh", "") or self.world_id)
        self.level_title = str(
            getattr(self.level, "title", "") or
            f"�� {self.level_index + 1} ��")

        plants = getattr(data, "plants", {}) or {}
        unlocked = list(getattr(self.app.save, "unlocked_plants", []) or [])
        rows = []
        seen = set()
        # content/plants.json ��˳��ͼ��˳��ֱ������
        for pid, plant in plants.items():
            rows.append(self._row(pid, plant, unlocked))
            seen.add(pid)
        # �浵���ѽ����������ݱ��ﻹû�ϲ�������ֲ��Ҳչʾ
        for pid in unlocked:
            if pid in seen or pid in plants:
                continue
            rows.append({
                "id": pid, "name_zh": pid, "cost": 0, "cooldown": 0,
                "art": "", "new": True,
            })
        self.available = rows

    @staticmethod
    def _row(pid, plant, unlocked):
        cost = _plant_attr(plant, "cost", 0) or 0
        try:
            cost = int(cost)
        except (TypeError, ValueError):
            cost = 0
        cooldown = _plant_attr(plant, "cooldown", 0) or 0
        try:
            cooldown = float(cooldown)
        except (TypeError, ValueError):
            cooldown = 0.0
        return {
            "id": str(pid),
            "name_zh": str(_plant_attr(plant, "name_zh", pid) or pid),
            "cost": cost,
            "cooldown": cooldown,
            "art": str(_plant_attr(plant, "art", "") or ""),
            "new": str(pid) in unlocked,
        }

    def _resolve_slots(self, slots):
        if slots is None:
            slots = getattr(self.level, "seed_bank", 6) or 6
        try:
            value = int(slots)
        except (TypeError, ValueError):
            value = 6
        return max(1, min(10, value))

    # ------------------------------------------------------------ ��������
    def enter(self):
        super().enter()
        self._load_data()
        self.selected = [pid for pid in self.selected
                         if any(c["id"] == pid for c in self.available)]
        self.selected = self.selected[: self.slots]
        self._refresh_start()
        self._update_max_scroll()
        try:
            self.app.audio.play_world(self.world_id)
        except Exception:
            pass

    def exit(self):
        self._bg = None

    # ------------------------------------------------------------ ����
    def _rows(self):
        return max(1, int(math.ceil(len(self.available) / float(COLS))))

    def _update_max_scroll(self):
        content_h = self._rows() * CARD_H + (self._rows() - 1) * GAP_Y
        self.max_scroll = float(max(0, content_h - VIEW_H))
        self.scroll = max(0.0, min(self.scroll, self.max_scroll))

    def _card_rect(self, index):
        row, col = divmod(index, COLS)
        x = GRID_X + col * (CARD_W + GAP_X)
        y = GRID_Y + row * (CARD_H + GAP_Y) - int(self.scroll)
        return pygame.Rect(x, y, CARD_W, CARD_H)

    def _in_view(self, rect):
        return rect.bottom > GRID_Y and rect.y < VIEW_BOTTOM

    def _refresh_start(self):
        self.btn_start.set_enabled(len(self.selected) == self.slots)
        self.btn_start.set_text("��ʼ" if len(self.selected) == self.slots
                                else f"���� {self.slots - len(self.selected)} ��")

    # ------------------------------------------------------------ ����
    def _back(self):
        self.app.switch("worldmap")

    def _toggle(self, index):
        if not (0 <= index < len(self.available)):
            return
        pid = self.available[index]["id"]
        if pid in self.selected:
            self.selected.remove(pid)
        elif len(self.selected) >= self.slots:
            self.toast.show(f"���ֻ��ѡ�� {self.slots} �����Ӱ�", 1.8)
            return
        else:
            self.selected.append(pid)
        self._refresh_start()

    def _start(self):
        if len(self.selected) != self.slots:
            self.toast.show(f"����Ҫѡ�� {self.slots - len(self.selected)} ��", 1.8)
            return
        deck = list(self.selected)
        app = self.app
        # ��Լ��ui_result ���ؿ������ȡ��pending_deck Ϊ��ǰ start_level
        # ��δ֧�� deck ����ʱ�Ĺ����غɣ����������棩��
        try:
            app.ui_result = list(deck)
        except Exception:
            pass
        try:
            app.pending_deck = list(deck)
        except Exception:
            pass
        try:
            app.start_level(self.world_id, self.level_index, deck=deck)
        except TypeError:
            try:
                app.start_level(self.world_id, self.level_index)
            except Exception as exc:
                self.toast.show(f"�޷�����ؿ���{exc}", 2.6)
        except Exception as exc:
            self.toast.show(f"�޷�����ؿ���{exc}", 2.6)

    # ------------------------------------------------------------ �¼�
    def handle(self, event):
        super().handle(event)
        if event.type == pygame.KEYDOWN:
            if event.key == pygame.K_ESCAPE:
                self._back()
                return
            if event.key in (pygame.K_RETURN, pygame.K_SPACE) and \
                    len(self.selected) == self.slots:
                self._start()
                return

        if self.btn_back.handle(event):
            return
        if self.btn_start.handle(event):
            return

        if event.type == pygame.MOUSEWHEEL:
            if self._viewport_rect().collidepoint(pygame.mouse.get_pos()):
                self._scroll_by(-event.y * 58)
            return

        if event.type == pygame.MOUSEBUTTONUP and event.button == 1:
            pos = event.pos
            if not self._viewport_rect().collidepoint(pos):
                return
            for i in range(len(self.available)):
                rect = self._card_rect(i)
                if self._in_view(rect) and rect.collidepoint(pos):
                    self._toggle(i)
                    return

    def _viewport_rect(self):
        return pygame.Rect(GRID_X - 8, GRID_Y - 4,
                           COLS * CARD_W + (COLS - 1) * GAP_X + 16,
                           VIEW_H + 8)

    def _scroll_by(self, delta):
        self.scroll = max(0.0, min(self.scroll + delta, self.max_scroll))

    # ------------------------------------------------------------ ����
    def update(self, dt):
        super().update(dt)
        self.toast.update(dt)
        self.btn_back.update(dt)
        self.btn_start.update(dt)

    # ------------------------------------------------------------ ����
    def _font_cached(self, size, bold=False):
        key = (int(size), bool(bold))
        font = self._fonts.get(key)
        if font is None:
            font = _font(self.app, size, bold)
            self._fonts[key] = font
        return font

    def _build_bg(self):
        surf = pygame.Surface((WIN_W, WIN_H))
        img = None
        try:
            img = ui.load_cover(self.app, "ui/launcher.png", (WIN_W, WIN_H))
        except Exception:
            img = None
        if img is not None:
            surf.blit(img, (0, 0))
        else:
            ui.draw_gradient(surf, (0, 0, WIN_W, WIN_H),
                             (66, 82, 58), (26, 34, 26))
        ui.draw_dim(surf, None, 196, (14, 18, 14))
        return surf

    def draw(self, surf):
        if self._bg is None:
            self._bg = self._build_bg()
        surf.blit(self._bg, (0, 0))

        # ����������
        ui.draw_gradient(surf, (0, 0, WIN_W, 96), (74, 56, 38), (50, 38, 26))
        pygame.draw.line(surf, ui.GOLD, (0, 95), (WIN_W, 95), 2)
        pygame.draw.rect(surf, (30, 24, 18), (0, 0, WIN_W, 96), 2)
        ui.text(surf, self._font_cached(30, True), "ѡ�����Ӱ�", (40, 22),
                ui.CREAM, shadow=(20, 14, 10))
        ui.text(surf, self._font_cached(15), f"{self.world_name} �� {self.level_title}",
                (42, 62), (226, 210, 178))
        ui.draw_chip(surf, self.app,
                     f"��ѡ {len(self.selected)} / {self.slots}",
                     (WIN_W - 250, 30), size=17,
                     bg=(38, 30, 22) if len(self.selected) == self.slots
                     else (56, 44, 32),
                     fg=ui.GOLD if len(self.selected) == self.slots else ui.CREAM,
                     pad_x=14, pad_y=8, radius=12, border=ui.GOLD_DARK)
        self.btn_back.draw(surf)

        # ��Ƭ��
        old_clip = surf.get_clip()
        surf.set_clip(pygame.Rect(0, GRID_Y - 4, WIN_W, VIEW_H + 8))
        if not self.available:
            ui.draw_panel(surf, pygame.Rect(360, 260, 560, 150))
            ui.text(surf, self._font_cached(20),
                    "ֲ��������δ���룬���Ժ�����", (640, 318),
                    ui.INK_SOFT, anchor="center")
        for i, card in enumerate(self.available):
            rect = self._card_rect(i)
            if not self._in_view(rect):
                continue
            self._draw_card(surf, rect, card)
        surf.set_clip(old_clip)

        if self.max_scroll > 0:
            self._draw_scrollbar(surf)

        # �ײ�������
        ui.draw_gradient(surf, (0, WIN_H - 100, WIN_W, 100),
                         (46, 36, 26), (30, 24, 18))
        pygame.draw.line(surf, (120, 92, 62), (0, WIN_H - 100), (WIN_W, WIN_H - 100), 2)
        ui.text(surf, self._font_cached(15),
                "�����Ƭѡ���ٴε��ȡ�� �� ���ַ�ҳ �� ESC ����",
                (40, WIN_H - 66), (214, 198, 170))
        if self.selected:
            preview = "��".join(c["name_zh"] for c in self.available
                               if c["id"] in self.selected)
            ui.text(surf, self._font_cached(14),
                    ui.fit_text(self._font_cached(14), preview, 620),
                    (40, WIN_H - 42), (170, 206, 160))
        self.btn_start.draw(surf)

        self.toast.draw(surf)
        self.draw_fade(surf)

    # ------------------------------------------------------------ ����ϸ��
    def _draw_card(self, surf, rect, card):
        selected = card["id"] in self.selected
        hover = rect.collidepoint(self.mouse)
        fill = (255, 248, 222) if selected else (
            (255, 253, 246) if hover else ui.PAPER)
        if selected:
            ui.draw_shadow(surf, rect, radius=12, alpha=88, offset=(0, 4))
            pygame.draw.rect(surf, fill, rect, border_radius=12)
            pygame.draw.rect(surf, ui.GOLD, rect, 3, border_radius=12)
        else:
            ui.draw_panel(surf, rect, fill=fill, border=ui.BORDER,
                          radius=12, border_width=2, shadow=True,
                          shadow_alpha=52)
        icon_rect = pygame.Rect(rect.x + 8, rect.y + 7, rect.w - 16, 74)
        ui.alpha_rect(surf, icon_rect, (238, 232, 214, 140), radius=8)
        self._draw_plant_icon(surf, icon_rect.inflate(-6, -6), card)

        if card["new"]:
            ui.draw_chip(surf, self.app, "��", (rect.x + 8, rect.y + 9),
                         size=12, bg=(198, 76, 54), fg=ui.CREAM,
                         pad_x=7, pad_y=2, radius=7)

        name_font = self._font_cached(16, True)
        name = ui.fit_text(name_font, card["name_zh"], rect.w - 18)
        ui.text(surf, name_font, name, (rect.centerx, rect.y + 92),
                ui.INK, anchor="midtop")

        # ��������
        ui.draw_sun(surf, (rect.x + 22, rect.bottom - 17), r=10, rays=False)
        ui.text(surf, self._font_cached(15, True), str(card["cost"]),
                (rect.x + 34, rect.bottom - 25), ui.INK)
        cd = card["cooldown"]
        cd_text = f"CD {cd:.0f}s" if cd else "CD ��"
        ui.text(surf, self._font_cached(12), cd_text,
                (rect.right - 9, rect.bottom - 23), ui.INK_FAINT,
                anchor="topright")

        if selected:
            center = (rect.right - 15, rect.y + 15)
            pygame.draw.circle(surf, ui.GREEN_DARK, center, 12)
            pygame.draw.circle(surf, ui.CREAM, center, 12, 2)
            ui.draw_check(surf, center, 14, ui.CREAM, width=3)

    def _draw_plant_icon(self, surf, rect, card):
        art = card.get("art") or ""
        if art:
            try:
                thumb = self.app.assets.db_thumb(art, rect.w - 2, rect.h - 2,
                                                 anim="Idle")
                if thumb:
                    surf.blit(thumb, thumb.get_rect(center=rect.center))
                    return
            except Exception:
                pass
            try:
                spr = self.app.assets.static_sprite(art, rect.h - 4)
                if spr is not None:
                    if spr.get_width() > rect.w - 2:
                        w = rect.w - 2
                        spr = pygame.transform.smoothscale(
                            spr, (w, max(1, int(spr.get_height() * w /
                                                max(1, spr.get_width())))))
                    surf.blit(spr, spr.get_rect(center=rect.center))
                    return
            except Exception:
                pass
        # ����ռλ���� id �ȶ�ȡɫ��Բ��ͷ�� + ��������
        pid = card["id"]
        color = _PLACEHOLDER_COLORS[sum(ord(c) for c in pid) %
                                   len(_PLACEHOLDER_COLORS)]
        center = rect.center
        radius = min(rect.w, rect.h) // 2 - 4
        pygame.draw.circle(surf, ui.shade(color, 0.7), center, radius + 2)
        pygame.draw.circle(surf, color, center, radius)
        pygame.draw.circle(surf, ui.mix(color, (255, 255, 255), 0.35),
                           (center[0] - radius // 3, center[1] - radius // 3),
                           max(4, radius // 3))
        label = card["name_zh"][:1] or "?"
        ui.text(surf, self._font_cached(max(14, radius), True), label,
                center, ui.CREAM, anchor="center")

    def _draw_scrollbar(self, surf):
        track = pygame.Rect(WIN_W - 16, GRID_Y, 8, VIEW_H)
        ui.alpha_rect(surf, track, (20, 18, 14, 120), radius=4)
        frac = VIEW_H / max(1.0, VIEW_H + self.max_scroll)
        thumb_h = max(40, int(VIEW_H * frac))
        travel = max(1, VIEW_H - thumb_h)
        t = self.scroll / self.max_scroll if self.max_scroll else 0.0
        thumb = pygame.Rect(track.x, track.y + int(travel * t), track.w, thumb_h)
        pygame.draw.rect(surf, (198, 172, 126), thumb, border_radius=4)


__all__ = ["SeedChooserScreen"]
