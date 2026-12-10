"""砸罐子（Vasebreaker）模式界靃6�9��?
- :class:`VasebreakerHubScreen`  关卡列表，读 ``content/minigames.json``�?- :class:`VasebreakerScreen`     包装 ``game.engine.modes.VasebreakerSession``�?
引擎或内容缺失时界面仍可构��?绘制，只显示提示，不抛异常��?"""
from __future__ import annotations

import json
import math
import random

import pygame

from .base import Screen
from . import widgets as ui

WIN_W, WIN_H = 1280, 720

ROW_H = 78
ROW_GAP = 8
LIST_X = 300
LIST_Y = 122
LIST_W = WIN_W - LIST_X - 36
LIST_BOTTOM = WIN_H - 56
LIST_VIEW_H = LIST_BOTTOM - LIST_Y

WORLD_NAMES = {
    "frontyard": "前院", "egypt": "埃及", "pirate": "海盗", "cowboy": "西部",
    "future": "未来", "dark": "黑暗", "beach": "海滩", "lostcity": "失落之城",
    "chinesegarden": "中式花园", "kongfu": "功夫", "plantagenet": "金雀�?,
    "losantosvice": "洛圣�?, "lunarrainbowmarket": "月虹市场",
}


def _font(app, size, bold=False):
    try:
        return app.font(size, bold)
    except Exception:
        try:
            return app.assets.font(size, bold)
        except Exception:
            return pygame.font.Font(None, int(size))


def _content_path(name):
    try:
        from .. import config
        return config.CONTENT_DIR / name
    except Exception:
        from pathlib import Path
        return Path(__file__).resolve().parents[2] / "content" / name


def _world_name(app, wid):
    try:
        world = app.data.world(wid)
        name = getattr(world, "name_zh", "") if world is not None else ""
        if name:
            return str(name)
    except Exception:
        pass
    return WORLD_NAMES.get(wid, wid)


def _fallback_levels(app):
    """content/minigames.json 尚未生成时，每个世界给一个可玩的示例关��?""
    worlds = []
    try:
        worlds = list(app.data.worlds) or []
    except Exception:
        worlds = []
    if not worlds:
        worlds = [type("W", (), {"id": wid, "name_zh": name})()
                  for wid, name in WORLD_NAMES.items()]
    out = []
    for idx, world in enumerate(worlds):
        wid = str(getattr(world, "id", "") or "frontyard")
        rng = random.Random(1000 + idx)
        cells = [(r, c) for r in range(5) for c in range(2, 8)]
        rng.shuffle(cells)
        vases = []
        for i, (r, c) in enumerate(cells[:16]):
            if i % 4 == 0:
                vases.append([r, c, "zombie", "basic"])
            elif i % 4 == 1:
                vases.append([r, c, "plant", "peashooter"])
            elif i % 4 == 2:
                vases.append([r, c, "sun", 25])
            else:
                vases.append([r, c, "plant", "sunflower"])
        out.append({
            "id": f"vase_{wid}_1",
            "world": wid,
            "title": f"{_world_name(app, wid)}·砸罐�?1",
            "sun": 0,
            "vases": vases,
            "fallback": True,
        })
    return out


def load_vasebreaker_levels(app):
    """读取 content/minigames.json；失败时返回内置示例关卡�?""
    raw = None
    try:
        path = _content_path("minigames.json")
        if path.exists():
            raw = json.loads(path.read_text(encoding="utf-8"))
    except Exception:
        raw = None
    entries = []
    if isinstance(raw, dict):
        entries = raw.get("vasebreaker") or raw.get("levels") or []
    elif isinstance(raw, list):
        entries = raw
    levels = []
    for i, entry in enumerate(entries or []):
        if not isinstance(entry, dict):
            continue
        wid = str(entry.get("world") or "frontyard")
        levels.append({
            "id": str(entry.get("id") or f"vase_{i}"),
            "world": wid,
            "title": str(entry.get("title") or
                         f"{_world_name(app, wid)}·砸罐�?{i + 1}"),
            "sun": entry.get("sun", 0) or 0,
            "vases": entry.get("vases") or [],
            "fallback": False,
        })
    if not levels:
        levels = _fallback_levels(app)
    return levels


class VasebreakerHubScreen(Screen):
    name = "minigames"

    def __init__(self, app):
        super().__init__(app)
        self._fonts = {}
        self._bg = None
        self.toast = ui.Toast(app)
        self.levels = load_vasebreaker_levels(app)
        self.worlds = []
        self.filter = None
        self.scroll = 0.0
        self.max_scroll = 0.0
        self.rows = []
        self.sidebar_rows = []
        self._build_filters()
        self.btn_back = ui.Button(
            app, (24, 22, 110, 46), "返回", on_click=self._back,
            style="cream", font_size=18)

    def _build_filters(self):
        counts = {}
        for level in self.levels:
            counts[level["world"]] = counts.get(level["world"], 0) + 1
        order = []
        try:
            order = [str(getattr(w, "id", "")) for w in self.app.data.worlds]
        except Exception:
            order = []
        for wid in counts:
            if wid not in order:
                order.append(wid)
        self.worlds = [(wid, _world_name(self.app, wid), counts[wid])
                       for wid in order if wid in counts]
        self.sidebar_rows = [(None, "全部关卡", len(self.levels))]
        self.sidebar_rows += [(wid, name, n) for wid, name, n in self.worlds]
        self._rebuild_rows()

    def _rebuild_rows(self):
        self.rows = [lv for lv in self.levels
                     if self.filter is None or lv["world"] == self.filter]
        content_h = len(self.rows) * (ROW_H + ROW_GAP)
        self.max_scroll = float(max(0, content_h - LIST_VIEW_H))
        self.scroll = max(0.0, min(self.scroll, self.max_scroll))

    # ------------------------------------------------------------ 生命周期
    def enter(self):
        super().enter()
        self.levels = load_vasebreaker_levels(self.app)
        self._build_filters()
        try:
            self.app.audio.play_menu()
        except Exception:
            pass

    def exit(self):
        self._bg = None

    def _back(self):
        self.app.switch("modes")

    def _open(self, level):
        try:
            self.app.ui_payload = level
        except Exception:
            pass
        try:
            self.app.switch("minigame_level")
        except KeyError:
            self.toast.show("砸罐子战斗界面尚未接�?, 2.4)
        except Exception as exc:
            self.toast.show(f"无法进入关卡：{exc}", 2.4)

    # ------------------------------------------------------------ 事件
    def handle(self, event):
        super().handle(event)
        if event.type == pygame.KEYDOWN and event.key == pygame.K_ESCAPE:
            self._back()
            return
        if self.btn_back.handle(event):
            return
        if event.type == pygame.MOUSEWHEEL:
            if pygame.Rect(LIST_X, LIST_Y, LIST_W, LIST_VIEW_H).collidepoint(
                    pygame.mouse.get_pos()):
                self.scroll = max(0.0, min(self.scroll - event.y * 60,
                                           self.max_scroll))
            return
        if event.type == pygame.MOUSEBUTTONUP and event.button == 1:
            pos = event.pos
            for i, (wid, _name, _n) in enumerate(self.sidebar_rows):
                rect = self._sidebar_rect(i)
                if rect.collidepoint(pos):
                    self.filter = wid
                    self._rebuild_rows()
                    return
            for i, level in enumerate(self.rows):
                rect = self._row_rect(i)
                if rect.collidepoint(pos) and self._row_visible(rect):
                    self._open(level)
                    return

    def _row_rect(self, index):
        return pygame.Rect(LIST_X, LIST_Y + index * (ROW_H + ROW_GAP) -
                           int(self.scroll), LIST_W, ROW_H)

    def _row_visible(self, rect):
        return rect.y >= LIST_Y - 2 and rect.bottom <= LIST_BOTTOM + 2

    def _sidebar_rect(self, index):
        return pygame.Rect(32, LIST_Y + index * 52, 240, 44)

    def update(self, dt):
        super().update(dt)
        self.toast.update(dt)
        self.btn_back.update(dt)

    # ------------------------------------------------------------ 绘制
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
            img = ui.load_cover(self.app, "lawn/frontyard.png", (WIN_W, WIN_H))
        except Exception:
            img = None
        if img is not None:
            surf.blit(img, (0, 0))
        else:
            ui.draw_gradient(surf, (0, 0, WIN_W, WIN_H),
                             (66, 82, 58), (24, 32, 24))
        ui.draw_dim(surf, None, 200, (12, 16, 14))
        return surf

    def draw(self, surf):
        if self._bg is None:
            self._bg = self._build_bg()
        surf.blit(self._bg, (0, 0))

        ui.draw_gradient(surf, (0, 0, WIN_W, 96), (74, 56, 38), (50, 38, 26))
        pygame.draw.line(surf, ui.GOLD, (0, 95), (WIN_W, 95), 2)
        pygame.draw.rect(surf, (30, 24, 18), (0, 0, WIN_W, 96), 2)
        ui.text(surf, self._font_cached(30, True), "砸罐�?, (40, 22),
                ui.CREAM, shadow=(20, 14, 10))
        ui.text(surf, self._font_cached(15),
                "敲开罐子，用掉落的阳光种植物，清光所有僵�?,
                (42, 62), (226, 210, 178))
        self.btn_back.draw(surf)

        self._draw_sidebar(surf)
        self._draw_list(surf)
        self.toast.draw(surf)
        self.draw_fade(surf)

    def _draw_sidebar(self, surf):
        panel = pygame.Rect(24, LIST_Y - 10, 256, LIST_BOTTOM - LIST_Y + 20)
        ui.draw_panel(surf, panel, fill=(38, 32, 24), border=(96, 78, 56),
                      radius=14, border_width=2, shadow=True, shadow_alpha=80)
        ui.text(surf, self._font_cached(14, True), "按世界筛�?,
                (panel.x + 16, panel.y + 12), (200, 186, 158))
        for i, (wid, name, count) in enumerate(self.sidebar_rows):
            rect = self._sidebar_rect(i)
            active = self.filter == wid
            hover = rect.collidepoint(self.mouse)
            if active:
                pygame.draw.rect(surf, (196, 154, 76), rect, border_radius=9)
            elif hover:
                pygame.draw.rect(surf, (58, 48, 36), rect, border_radius=9)
            color = (36, 28, 20) if active else (224, 212, 186)
            ui.text(surf, self._font_cached(16, active), name,
                    (rect.x + 14, rect.centery), color, anchor="midleft")
            ui.text(surf, self._font_cached(13), str(count),
                    (rect.right - 14, rect.centery),
                    (60, 44, 26) if active else (168, 152, 126),
                    anchor="midright")

    def _draw_list(self, surf):
        old_clip = surf.get_clip()
        surf.set_clip(pygame.Rect(LIST_X - 4, LIST_Y - 4, LIST_W + 8,
                                  LIST_VIEW_H + 8))
        if not self.rows:
            ui.draw_panel(surf, pygame.Rect(LIST_X, LIST_Y, LIST_W, 160),
                          fill=(42, 36, 28), border=(96, 78, 56))
            ui.text(surf, self._font_cached(18), "该世界暂无砸罐子关卡",
                    (LIST_X + LIST_W // 2, LIST_Y + 80), (206, 192, 166),
                    anchor="center")
        for i, level in enumerate(self.rows):
            rect = self._row_rect(i)
            if rect.bottom < LIST_Y or rect.y > LIST_BOTTOM:
                continue
            self._draw_row(surf, rect, level)
        surf.set_clip(old_clip)
        if self.max_scroll > 0:
            track = pygame.Rect(WIN_W - 22, LIST_Y, 8, LIST_VIEW_H)
            ui.alpha_rect(surf, track, (20, 18, 14, 130), radius=4)
            frac = LIST_VIEW_H / (LIST_VIEW_H + self.max_scroll)
            h = max(40, int(LIST_VIEW_H * frac))
            t = self.scroll / self.max_scroll if self.max_scroll else 0.0
            thumb = pygame.Rect(track.x, track.y + int((LIST_VIEW_H - h) * t),
                                track.w, h)
            pygame.draw.rect(surf, (198, 172, 126), thumb, border_radius=4)

    def _draw_row(self, surf, rect, level):
        hover = rect.collidepoint(self.mouse)
        ui.draw_panel(surf, rect, fill=(48, 40, 30) if not hover
                      else (62, 52, 38), border=(104, 84, 58),
                      radius=12, border_width=2, shadow=hover,
                      shadow_alpha=70)
        pygame.draw.circle(surf, (30, 26, 20), (rect.x + 42, rect.centery), 28)
        pygame.draw.circle(surf, (168, 126, 74), (rect.x + 42, rect.centery), 26)
        pygame.draw.circle(surf, (214, 178, 120), (rect.x + 42, rect.centery), 26, 2)
        ui.text(surf, self._font_cached(22, True), "�?,
                (rect.x + 42, rect.centery), (56, 38, 22), anchor="center")
        ui.text(surf, self._font_cached(20, True), level["title"],
                (rect.x + 84, rect.centery - 12), (244, 236, 214))
        vases = len(level.get("vases") or [])
        ui.text(surf, self._font_cached(13),
                f"{_world_name(self.app, level['world'])} · 罐子 {vases} �?· "
                f"起始阳光 {int(level.get('sun') or 0)}",
                (rect.x + 84, rect.centery + 14), (176, 164, 140))
        ui.draw_chip(surf, self.app, "弢��?, (rect.right - 96, rect.centery - 16),
                     size=14, bg=(247, 201, 72), fg=(32, 24, 14),
                     pad_x=16, pad_y=6, radius=9)


class VasebreakerScreen(Screen):
    name = "minigame_level"

    def __init__(self, app):
        super().__init__(app)
        self._fonts = {}
        self._bg = None
        self.toast = ui.Toast(app)
        self.mg_def = None
        self.session = None
        self.error = ""
        self.paused = False
        self.result = None
        self._finish_applied = False
        self.btn_pause = ui.Button(
            app, (WIN_W - 96, 20, 64, 58), "�?, on_click=self._toggle_pause,
            style="cream", font_size=22)
        self.btn_result_back = ui.Button(
            app, (360, 452, 264, 56), "返回列表", on_click=self._back,
            style="cream", font_size=20)
        self.btn_result_replay = ui.Button(
            app, (656, 452, 264, 56), "重玩", on_click=self._replay,
            style="primary", font_size=20)
        self.btn_resume = ui.Button(
            app, (460, 320, 360, 54), "继续游戏", on_click=self._toggle_pause,
            style="green", font_size=21)
        self.btn_pause_back = ui.Button(
            app, (540, 392, 200, 48), "返回列表", on_click=self._back,
            style="cream", font_size=17)
        self.btn_retry = ui.Button(
            app, (540, 408, 200, 50), "重新加载", on_click=self._build_session,
            style="primary", font_size=18)
        self.btn_placeholder_back = ui.Button(
            app, (540, 486, 200, 48), "返回列表", on_click=self._back,
            style="cream", font_size=18)

    # ------------------------------------------------------------ 生命周期
    def enter(self):
        super().enter()
        self.mg_def = getattr(self.app, "ui_payload", None)
        if not isinstance(self.mg_def, dict):
            self.mg_def = getattr(self.app, "pending_minigame", None)
        self._build_session()
        try:
            wid = (self.mg_def or {}).get("world", "frontyard") \
                if isinstance(self.mg_def, dict) else "frontyard"
            self.app.audio.play_world(wid)
        except Exception:
            pass

    def exit(self):
        self.session = None

    def _build_session(self):
        self.session = None
        self.error = ""
        self.paused = False
        self.result = None
        self._finish_applied = False
        if not isinstance(self.mg_def, dict):
            self.error = "没有选中的砸罐子关卡"
            return
        try:
            from ..engine.modes import VasebreakerSession
        except ImportError as exc:
            self.error = f"砸罐子引擎尚未就绪：{exc}"
            return
        except Exception as exc:
            self.error = f"砸罐子引擎加载失败：{exc}"
            return
        try:
            self.session = VasebreakerSession(
                self.app, self.mg_def, on_finish=self._on_finish)
        except Exception as exc:
            self.session = None
            self.error = f"砸罐子初始化失败：{exc}"

    def _on_finish(self, won=False, *args, **kwargs):
        self.result = bool(won)
        if self._finish_applied:
            return
        self._finish_applied = True
        try:
            self.app.audio.play_jingle("victory" if won else "defeat")
        except Exception:
            pass
        self.toast.show("罐子全清，胜利！" if won else "僵尸突破了防�?, 2.6)

    # ------------------------------------------------------------ 动作
    def _back(self):
        self.app.switch("minigames")

    def _toggle_pause(self):
        if self.session is None:
            return
        if self._status() != "playing":
            return
        self.paused = not self.paused

    def _replay(self):
        self._build_session()
        if self.session is None:
            self.toast.show(self.error or "关卡重新加载失败", 2.6)

    def _status(self):
        return str(getattr(self.session, "status", "playing")) \
            if self.session is not None else "none"

    # ------------------------------------------------------------ 事件
    def handle(self, event):
        super().handle(event)
        status = self._status()

        if event.type == pygame.KEYDOWN and event.key == pygame.K_ESCAPE:
            self._back()
            return

        if status in ("won", "lost"):
            self.btn_result_back.handle(event)
            self.btn_result_replay.handle(event)
            return

        if self.session is None:
            self.btn_retry.handle(event)
            self.btn_placeholder_back.handle(event)
            return

        if self.paused:
            self.btn_resume.handle(event)
            self.btn_pause_back.handle(event)
            return

        if self.btn_pause.handle(event):
            return
        if event.type == pygame.MOUSEBUTTONDOWN and event.button == 1:
            try:
                self.session.handle_mouse_down(event.pos)
            except Exception as exc:
                self.error = f"砸罐子运行异常：{exc}"
                self.session = None

    def update(self, dt):
        super().update(dt)
        self.toast.update(dt)
        if self.session is None or self.paused:
            return
        if self._status() != "playing":
            return
        try:
            self.session.update(dt)
        except Exception as exc:
            self.error = f"砸罐子运行异常：{exc}"
            self.session = None

    # ------------------------------------------------------------ 绘制
    def _font_cached(self, size, bold=False):
        key = (int(size), bool(bold))
        font = self._fonts.get(key)
        if font is None:
            font = _font(self.app, size, bold)
            self._fonts[key] = font
        return font

    def _build_bg(self):
        surf = pygame.Surface((WIN_W, WIN_H))
        wid = (self.mg_def or {}).get("world", "frontyard") \
            if isinstance(self.mg_def, dict) else "frontyard"
        img = None
        try:
            img = ui.load_cover(self.app, f"lawn/{wid}.png", (WIN_W, WIN_H))
        except Exception:
            img = None
        if img is not None:
            surf.blit(img, (0, 0))
        else:
            ui.draw_gradient(surf, (0, 0, WIN_W, WIN_H),
                             (74, 92, 62), (28, 38, 26))
        ui.draw_dim(surf, None, 90, (10, 14, 10))
        return surf

    def draw(self, surf):
        if self._bg is None:
            self._bg = self._build_bg()
        surf.blit(self._bg, (0, 0))

        if self.session is not None:
            try:
                self.session.draw(surf)
            except Exception as exc:
                self.error = f"砸罐子绘制异常：{exc}"
                self.session = None

        if self.session is None:
            self._draw_placeholder(surf)
        else:
            self._draw_hud(surf)
            if self._status() in ("won", "lost"):
                self._draw_result(surf)
            elif self.paused:
                self._draw_pause(surf)

        self.toast.draw(surf)
        self.draw_fade(surf)

    def _draw_hud(self, surf):
        title = str((self.mg_def or {}).get("title", "砸罐�?))
        ui.draw_gradient(surf, (0, 0, WIN_W, 88), (44, 34, 24), (28, 22, 16))
        pygame.draw.line(surf, ui.GOLD_DARK, (0, 87), (WIN_W, 87), 2)
        ui.text(surf, self._font_cached(24, True), title, (28, 16), ui.CREAM,
                shadow=(14, 10, 6))
        progress = ""
        try:
            total = len(getattr(self.session, "vases", []) or [])
            left = sum(1 for v in (getattr(self.session, "vases", []) or [])
                       if not getattr(v, "broken", getattr(v, "opened", False)))
            if total:
                progress = f"罐子 {total - left} / {total}"
        except Exception:
            progress = ""
        sun = getattr(self.session, "sun", None)
        info = []
        if sun is not None:
            info.append(f"阳光 {sun}")
        if progress:
            info.append(progress)
        if info:
            ui.text(surf, self._font_cached(16), "   ".join(info),
                    (30, 56), (226, 208, 168))
        self.btn_pause.draw(surf)

    def _draw_result(self, surf):
        ui.draw_dim(surf, None, 150)
        panel = pygame.Rect(320, 168, 640, 384)
        ui.draw_panel(surf, panel, fill=ui.PAPER, border=ui.BROWN,
                      radius=18, border_width=3)
        pygame.draw.rect(surf, ui.BROWN, (panel.x, panel.y, panel.w, 74),
                         border_top_left_radius=18, border_top_right_radius=18)
        won = self._status() == "won"
        title = "砸罐子完成！" if won else "防线失守"
        ui.text(surf, self._font_cached(38, True), title,
                (panel.centerx, panel.y + 37),
                ui.GOLD if won else (236, 196, 176), anchor="center",
                shadow=(30, 20, 12))
        msg = str(getattr(self.session, "message", "") or "")
        if not msg:
            msg = "扢�有罐子都被敲弢�，僵尸清空��? if won else \
                "僵尸冲进了房子，再试丢�次吧�?
        ui.draw_wrapped(surf, self._font_cached(18), msg,
                        pygame.Rect(panel.x + 60, panel.y + 108,
                                    panel.w - 120, 110),
                        color=ui.INK_SOFT, line_height=27, align="center")
        self.btn_result_back.draw(surf)
        self.btn_result_replay.draw(surf)

    def _draw_pause(self, surf):
        ui.draw_dim(surf, None, 140)
        panel = pygame.Rect(400, 196, 480, 300)
        ui.draw_panel(surf, panel, fill=ui.PAPER, border=ui.BROWN,
                      radius=18, border_width=3)
        pygame.draw.rect(surf, ui.BROWN, (panel.x, panel.y, panel.w, 66),
                         border_top_left_radius=18, border_top_right_radius=18)
        ui.text(surf, self._font_cached(30, True), "已暂�?,
                (panel.centerx, panel.y + 33), ui.GOLD, anchor="center")
        ui.text(surf, self._font_cached(15), "ESC 返回关卡列表",
                (panel.centerx, 282), ui.INK_SOFT, anchor="center")
        self.btn_resume.draw(surf)
        self.btn_pause_back.draw(surf)

    def _draw_placeholder(self, surf):
        panel = pygame.Rect(260, 190, 760, 380)
        ui.draw_panel(surf, panel, fill=ui.PAPER, border=ui.BROWN,
                      radius=18, border_width=3)
        pygame.draw.rect(surf, ui.BROWN, (panel.x, panel.y, panel.w, 72),
                         border_top_left_radius=18, border_top_right_radius=18)
        ui.text(surf, self._font_cached(30, True), "砸罐子关�?,
                (panel.centerx, panel.y + 36), ui.GOLD, anchor="center")
        msg = self.error or "关卡数据缺失"
        ui.draw_wrapped(surf, self._font_cached(16), msg,
                        pygame.Rect(panel.x + 60, panel.y + 100,
                                    panel.w - 120, 120),
                        color=ui.INK_SOFT, line_height=24, align="center")
        ui.text(surf, self._font_cached(14),
                "引擎接入 game/engine/modes.py 后即可开�?,
                (panel.centerx, 432), ui.INK_FAINT, anchor="center")
        self.btn_retry.draw(surf)
        self.btn_placeholder_back.draw(surf)


__all__ = ["VasebreakerHubScreen", "VasebreakerScreen",
           "load_vasebreaker_levels"]

