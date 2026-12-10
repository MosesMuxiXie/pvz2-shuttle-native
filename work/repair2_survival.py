"""生存无尽模式：��世�?+ 战斗包装�?
- :class:`SurvivalHubScreen`  世界选择卡片�?- :class:`SurvivalScreen`     包装 ``game.engine.modes.SurvivalSession``�?  HUD 显示分数/波次，结算显示并保存朢�佳纪录��?"""
from __future__ import annotations

import pygame

from .base import Screen
from . import widgets as ui

WIN_W, WIN_H = 1280, 720

CARD_W, CARD_H = 286, 206
GAP_X, GAP_Y = 20, 22
COLS = 4
GRID_X = (WIN_W - (COLS * CARD_W + (COLS - 1) * GAP_X)) // 2
GRID_Y = 172

WORLD_NAMES = {
    "frontyard": "前院", "egypt": "埃及", "pirate": "海盗", "cowboy": "西部",
    "future": "未来", "dark": "黑暗", "beach": "海滩", "lostcity": "失落之城",
    "chinesegarden": "中式花园", "kongfu": "功夫", "plantagenet": "金雀�?,
    "losantosvice": "洛圣�?, "lunarrainbowmarket": "月虹市场",
}
WORLD_EN = {
    "frontyard": "FRONTYARD", "egypt": "ANCIENT EGYPT", "pirate": "PIRATE SEAS",
    "cowboy": "WILD WEST", "future": "FAR FUTURE", "dark": "DARK AGES",
    "beach": "BIG WAVE BEACH", "lostcity": "LOST CITY",
    "chinesegarden": "CHINESE GARDEN", "kongfu": "KONG FU",
    "plantagenet": "PLANTAGENET", "losantosvice": "LOS SANTOS VICE",
    "lunarrainbowmarket": "LUNAR RAINBOW MARKET",
}
WORLD_PALETTES = {
    "frontyard": ((116, 176, 96), (62, 122, 66)),
    "egypt": ((226, 188, 104), (150, 108, 58)),
    "pirate": ((92, 160, 178), (38, 92, 108)),
    "cowboy": ((214, 158, 92), (132, 78, 46)),
    "future": ((116, 188, 192), (54, 112, 138)),
    "dark": ((138, 120, 174), (60, 48, 88)),
    "beach": ((108, 190, 206), (42, 118, 138)),
    "lostcity": ((176, 186, 108), (94, 112, 58)),
    "chinesegarden": ((206, 124, 116), (114, 56, 52)),
    "kongfu": ((220, 170, 96), (130, 84, 44)),
    "plantagenet": ((156, 180, 126), (82, 100, 68)),
}


def _font(app, size, bold=False):
    try:
        return app.font(size, bold)
    except Exception:
        try:
            return app.assets.font(size, bold)
        except Exception:
            return pygame.font.Font(None, int(size))


def _world_defs(app):
    worlds = []
    try:
        worlds = list(app.data.worlds) or []
    except Exception:
        worlds = []
    if not worlds:
        worlds = [type("W", (), {"id": wid, "name_zh": name,
                                "name_en": WORLD_EN.get(wid, wid),
                                "desc_zh": ""})()
                  for wid, name in WORLD_NAMES.items()]
    return worlds


def _is_unlocked(app, wid):
    try:
        save = app.save
        if hasattr(save, "unlocked") and save.unlocked(wid):
            return True
        return wid in (getattr(save, "unlocked_worlds", []) or [])
    except Exception:
        return True


def _best_for(app, wid):
    best = getattr(app.save, "best_survival", None)
    if not isinstance(best, dict):
        return None
    if best.get("world") not in (None, "", wid):
        return None
    try:
        return {"wave": int(best.get("wave", 0) or 0),
                "score": int(best.get("score", 0) or 0)}
    except (TypeError, ValueError):
        return None


class SurvivalHubScreen(Screen):
    name = "survival"

    def __init__(self, app):
        super().__init__(app)
        self._fonts = {}
        self._bg = None
        self.toast = ui.Toast(app)
        self.worlds = _world_defs(app)
        self.cards = []
        self._layout()
        self.btn_back = ui.Button(
            app, (24, 22, 110, 46), "返回", on_click=self._back,
            style="cream", font_size=18)

    def _layout(self):
        self.cards = []
        for i, world in enumerate(self.worlds):
            row, col = divmod(i, COLS)
            rect = pygame.Rect(GRID_X + col * (CARD_W + GAP_X),
                               GRID_Y + row * (CARD_H + GAP_Y),
                               CARD_W, CARD_H)
            self.cards.append((rect, world))

    def enter(self):
        super().enter()
        try:
            self.app.audio.play_menu()
        except Exception:
            pass

    def exit(self):
        self._bg = None

    def _back(self):
        self.app.switch("modes")

    def _open(self, world):
        wid = str(getattr(world, "id", "") or "frontyard")
        if not _is_unlocked(self.app, wid):
            self.toast.show("该世界尚未解锁，先��关前面的世界吧", 2.2)
            return
        payload = {"world": wid,
                   "title": f"{WORLD_NAMES.get(wid, wid)}·生存无尽"}
        try:
            self.app.ui_payload = payload
        except Exception:
            pass
        try:
            self.app.switch("survival_level")
        except KeyError:
            self.toast.show("生存战斗界面尚未接入", 2.4)
        except Exception as exc:
            self.toast.show(f"无法进入生存模式：{exc}", 2.4)

    def handle(self, event):
        super().handle(event)
        if event.type == pygame.KEYDOWN and event.key == pygame.K_ESCAPE:
            self._back()
            return
        if self.btn_back.handle(event):
            return
        if event.type == pygame.MOUSEBUTTONUP and event.button == 1:
            for rect, world in self.cards:
                if rect.collidepoint(event.pos):
                    self._open(world)
                    return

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
                             (70, 86, 60), (24, 32, 24))
        ui.draw_dim(surf, None, 200, (12, 16, 14))
        return surf

    def draw(self, surf):
        if self._bg is None:
            self._bg = self._build_bg()
        surf.blit(self._bg, (0, 0))

        ui.draw_gradient(surf, (0, 0, WIN_W, 96), (74, 56, 38), (50, 38, 26))
        pygame.draw.line(surf, ui.GOLD, (0, 95), (WIN_W, 95), 2)
        pygame.draw.rect(surf, (30, 24, 18), (0, 0, WIN_W, 96), 2)
        ui.text(surf, self._font_cached(30, True), "生存无尽", (40, 22),
                ui.CREAM, shadow=(20, 14, 10))
        ui.text(surf, self._font_cached(15),
                "选择世界，僵尸会永无止境地涌来����纪录会保存在存档里",
                (42, 62), (226, 210, 178))
        self.btn_back.draw(surf)

        for rect, world in self.cards:
            self._draw_card(surf, rect, world)

        ui.text(surf, self._font_cached(14),
                "点击世界弢��?· 分数与波次会记录为最佳成�?· ESC 返回",
                (WIN_W // 2, WIN_H - 34), (198, 186, 162), anchor="center")
        self.toast.draw(surf)
        self.draw_fade(surf)

    def _draw_card(self, surf, rect, world):
        wid = str(getattr(world, "id", "") or "frontyard")
        hover = rect.collidepoint(self.mouse)
        unlocked = _is_unlocked(self.app, wid)
        body = rect.move(0, -3) if hover else rect
        c1, c2 = WORLD_PALETTES.get(wid, ((120, 150, 110), (60, 82, 56)))
        try:
            tint = getattr(world, "bg_tint", None)
            if tint:
                c1 = tuple(tint)[:3]
        except Exception:
            pass
        ui.draw_shadow(surf, body, radius=14, alpha=90,
                       offset=(0, 6 if hover else 4))
        pygame.draw.rect(surf, c2, body, border_radius=14)
        img = None
        try:
            img = ui.load_cover(self.app, f"lawn/{wid}.png",
                                (body.w, body.h))
        except Exception:
            img = None
        if img is not None:
            surf.blit(img, body.topleft)
        else:
            ui.draw_gradient(surf, body, c1, c2, radius=14)
        # 底部压暗，保证文字可�?        ui.draw_gradient(surf, pygame.Rect(body.x, body.y + body.h - 104,
                                           body.w, 104),
                         (18, 16, 12, 0), (16, 14, 10, 232))
        border = ui.GOLD if hover else (ui.shade(c1, 0.55))
        pygame.draw.rect(surf, border, body, 3, border_radius=14)

        ui.text(surf, self._font_cached(24, True),
                WORLD_NAMES.get(wid, str(getattr(world, "name_zh", wid))),
                (body.x + 16, body.bottom - 78), ui.CREAM,
                shadow=(16, 12, 8))
        ui.text(surf, self._font_cached(11),
                WORLD_EN.get(wid, wid.upper()), (body.x + 16, body.bottom - 48),
                (216, 200, 170))
        best = _best_for(self.app, wid)
        if best and best["wave"]:
            ui.draw_chip(surf, self.app,
                         f"朢�佳第 {best['wave']} �?· {best['score']} �?,
                         (body.right - 12, body.bottom - 26), size=12,
                         bg=(20, 18, 14), fg=ui.GOLD, pad_x=9, pad_y=4,
                         radius=8, anchor="topright")
        else:
            ui.draw_chip(surf, self.app, "尚无纪录",
                         (body.right - 12, body.bottom - 26), size=12,
                         bg=(20, 18, 14), fg=(196, 182, 156),
                         pad_x=9, pad_y=4, radius=8, anchor="topright")
        if not unlocked:
            ui.draw_dim(surf, (body.x + 2, body.y + 2,
                               body.w - 4, body.h - 4), 130, (8, 10, 8))
            ui.draw_lock(surf, body.center, 46)
            ui.text(surf, self._font_cached(15, True), "尚未解锁",
                    (body.centerx, body.centery + 46), ui.CREAM,
                    anchor="center")


class SurvivalScreen(Screen):
    name = "survival_level"

    def __init__(self, app):
        super().__init__(app)
        self._fonts = {}
        self._bg = None
        self.toast = ui.Toast(app)
        self.world_id = "frontyard"
        self.payload = None
        self.session = None
        self.error = ""
        self.final_won = False
        self.final_score = 0
        self.final_wave = 0
        self.new_best = False
        self._finish_applied = False
        self.btn_pause = ui.Button(
            app, (WIN_W - 96, 20, 64, 58), "�?, on_click=self._toggle_pause,
            style="cream", font_size=22)
        self.btn_result_back = ui.Button(
            app, (360, 452, 264, 56), "返回列表", on_click=self._back,
            style="cream", font_size=20)
        self.btn_result_replay = ui.Button(
            app, (656, 452, 264, 56), "再来丢�屢�", on_click=self._replay,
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
        self.payload = getattr(self.app, "ui_payload", None)
        if isinstance(self.payload, dict):
            self.world_id = str(self.payload.get("world") or "frontyard")
        else:
            self.payload = None
            self.world_id = "frontyard"
        self._build_session()
        try:
            self.app.audio.play_world(self.world_id)
        except Exception:
            pass

    def exit(self):
        self.session = None

    def _build_session(self):
        self.session = None
        self.error = ""
        self.final_won = False
        self.final_score = 0
        self.final_wave = 0
        self.new_best = False
        self._finish_applied = False
        try:
            from ..engine.modes import SurvivalSession
        except ImportError as exc:
            self.error = f"生存引擎尚未就绪：{exc}"
            return
        except Exception as exc:
            self.error = f"生存引擎加载失败：{exc}"
            return
        try:
            self.session = SurvivalSession(
                self.app, self.world_id, on_finish=self._on_finish)
        except Exception as exc:
            self.session = None
            self.error = f"生存模式初始化失败：{exc}"

    def _on_finish(self, won=False, score=0, *args, **kwargs):
        self.final_won = bool(won)
        try:
            self.final_score = int(score)
        except (TypeError, ValueError):
            self.final_score = 0
        self.final_wave = int(getattr(self.session, "endless_wave", 0) or 0) \
            if self.session is not None else 0
        if self._finish_applied:
            return
        self._finish_applied = True
        self._store_best(self.final_wave, self.final_score)
        try:
            self.app.audio.play_jingle("victory" if won else "defeat")
        except Exception:
            pass

    def _store_best(self, wave, score):
        save = getattr(self.app, "save", None)
        if save is None:
            return
        best = getattr(save, "best_survival", None)
        if not isinstance(best, dict):
            best = {}
        prev = 0
        try:
            prev = int(best.get("score", 0) or 0)
        except (TypeError, ValueError):
            prev = 0
        try:
            prev_wave = int(best.get("wave", 0) or 0)
        except (TypeError, ValueError):
            prev_wave = 0
        if score > prev or (score == prev and wave > prev_wave):
            self.new_best = True
            try:
                save.best_survival = {"world": self.world_id,
                                      "wave": int(wave),
                                      "score": int(score)}
            except Exception:
                pass
            try:
                save.save()
            except Exception:
                pass

    # ------------------------------------------------------------ 动作
    def _back(self):
        self.app.switch("survival")

    def _toggle_pause(self):
        if self.session is None or self._status() != "playing":
            return
        toggle = getattr(self.session, "toggle_pause", None)
        if callable(toggle):
            try:
                toggle()
                return
            except Exception:
                pass
        self.session.paused = not bool(getattr(self.session, "paused", False))

    def _replay(self):
        self._build_session()
        if self.session is None:
            self.toast.show(self.error or "生存模式重新加载失败", 2.6)

    def _status(self):
        if self.session is None:
            return "none"
        return str(getattr(self.session, "status", "playing"))

    def _paused(self):
        return bool(getattr(self.session, "paused", False)) \
            if self.session is not None else False

    # ------------------------------------------------------------ 事件
    def handle(self, event):
        super().handle(event)
        status = self._status()

        if event.type == pygame.KEYDOWN:
            if event.key == pygame.K_ESCAPE:
                self._back()
                return
            if self.session is None:
                if event.key in (pygame.K_RETURN, pygame.K_r):
                    self._build_session()
                return
            if status != "playing":
                if event.key in (pygame.K_RETURN, pygame.K_r):
                    self._replay()
                return
            if not self._paused():
                try:
                    self.session.handle_event(event)
                except Exception:
                    pass
                return

        if status != "playing":
            self.btn_result_back.handle(event)
            self.btn_result_replay.handle(event)
            return

        if self.session is None:
            self.btn_retry.handle(event)
            self.btn_placeholder_back.handle(event)
            return

        if self._paused():
            self.btn_resume.handle(event)
            self.btn_pause_back.handle(event)
            return

        if self.btn_pause.handle(event):
            return
        try:
            self.session.handle_event(event)
        except Exception as exc:
            self.error = f"生存模式运行异常：{exc}"
            self.session = None

    def update(self, dt):
        super().update(dt)
        self.toast.update(dt)
        if self.session is None or self._status() != "playing":
            return
        if self._paused():
            return
        try:
            self.session.update(dt)
        except Exception as exc:
            self.error = f"生存模式运行异常：{exc}"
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
        img = None
        try:
            img = ui.load_cover(self.app, f"lawn/{self.world_id}.png",
                                (WIN_W, WIN_H))
        except Exception:
            img = None
        if img is not None:
            surf.blit(img, (0, 0))
        else:
            c1, c2 = WORLD_PALETTES.get(self.world_id,
                                        ((116, 176, 96), (62, 122, 66)))
            ui.draw_gradient(surf, (0, 0, WIN_W, WIN_H), c1, c2)
        return surf

    def draw(self, surf):
        if self._bg is None:
            self._bg = self._build_bg()
        surf.blit(self._bg, (0, 0))

        if self.session is not None:
            try:
                self.session.draw(surf)
            except Exception as exc:
                self.error = f"生存模式绘制异常：{exc}"
                self.session = None

        if self.session is None:
            self._draw_placeholder(surf)
        else:
            self._draw_stats(surf)
            if self._status() != "playing":
                self._draw_result(surf)
            elif self._paused():
                self._draw_pause(surf)

        self.toast.draw(surf)
        self.draw_fade(surf)

    def _draw_stats(self, surf):
        score = int(getattr(self.session, "score", 0) or 0)
        wave = int(getattr(self.session, "endless_wave", 0) or 0)
        spawned = int(getattr(self.session, "spawned_total", 0) or 0)
        panel = pygame.Rect(WIN_W - 268, 120, 244, 86)
        ui.draw_panel(surf, panel, fill=(26, 22, 16), border=ui.GOLD_DARK,
                      radius=12, border_width=2, shadow=True, shadow_alpha=80)
        ui.text(surf, self._font_cached(12), "生存分数",
                (panel.x + 14, panel.y + 10), (190, 176, 148))
        ui.text(surf, self._font_cached(26, True), f"{score}", (panel.x + 14,
                                                               panel.y + 26),
                ui.GOLD, shadow=(20, 14, 8))
        ui.text(surf, self._font_cached(13), f"�?{wave} �?,
                (panel.right - 14, panel.y + 32), ui.CREAM, anchor="topright")
        ui.text(surf, self._font_cached(12), f"已出僵尸 {spawned}",
                (panel.right - 14, panel.y + 54), (176, 164, 140),
                anchor="topright")
        self.btn_pause.draw(surf)
        world_name = WORLD_NAMES.get(self.world_id, self.world_id)
        ui.text(surf, self._font_cached(15, True), f"{world_name}·生存无尽",
                (24, 24), ui.CREAM, shadow=(16, 12, 8))

    def _draw_result(self, surf):
        ui.draw_dim(surf, None, 150)
        panel = pygame.Rect(320, 168, 640, 384)
        ui.draw_panel(surf, panel, fill=ui.PAPER, border=ui.BROWN,
                      radius=18, border_width=3)
        pygame.draw.rect(surf, ui.BROWN, (panel.x, panel.y, panel.w, 74),
                         border_top_left_radius=18, border_top_right_radius=18)
        won = self.final_won or self._status() == "won"
        title = "生存挑战结束" if not won else "撑过了这丢�屢��?
        ui.text(surf, self._font_cached(36, True), title,
                (panel.centerx, panel.y + 37),
                ui.GOLD if won else (236, 196, 176), anchor="center",
                shadow=(30, 20, 12))
        score = self.final_score or int(getattr(self.session, "score", 0) or 0)
        wave = self.final_wave or int(getattr(self.session, "endless_wave", 0) or 0)
        ui.text(surf, self._font_cached(44, True), f"{score}",
                (panel.centerx, panel.y + 108), ui.INK)
        ui.text(surf, self._font_cached(15), "�?,
                (panel.centerx + 58, panel.y + 128), ui.INK_SOFT)
        ui.text(surf, self._font_cached(17), f"坚持到第 {wave} �?,
                (panel.centerx, panel.y + 164), ui.INK_SOFT, anchor="midtop")
        best = _best_for(self.app, self.world_id)
        if self.new_best or not best:
            ui.draw_chip(surf, self.app, "新纪录！",
                         (panel.centerx, panel.y + 202), size=15,
                         bg=(247, 201, 72), fg=(44, 30, 12),
                         pad_x=16, pad_y=6, radius=10, anchor="midtop")
        else:
            ui.text(surf, self._font_cached(14),
                    f"朢�佳：�?{best['wave']} �?· {best['score']} �?,
                    (panel.centerx, panel.y + 208), ui.INK_FAINT,
                    anchor="midtop")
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
        ui.text(surf, self._font_cached(15), "ESC 返回世界选择",
                (panel.centerx, 282), ui.INK_SOFT, anchor="center")
        self.btn_resume.draw(surf)
        self.btn_pause_back.draw(surf)

    def _draw_placeholder(self, surf):
        panel = pygame.Rect(260, 190, 760, 380)
        ui.draw_panel(surf, panel, fill=ui.PAPER, border=ui.BROWN,
                      radius=18, border_width=3)
        pygame.draw.rect(surf, ui.BROWN, (panel.x, panel.y, panel.w, 72),
                         border_top_left_radius=18, border_top_right_radius=18)
        ui.text(surf, self._font_cached(30, True), "生存无尽",
                (panel.centerx, panel.y + 36), ui.GOLD, anchor="center")
        msg = self.error or "生存模式数据缺失"
        ui.draw_wrapped(surf, self._font_cached(16), msg,
                        pygame.Rect(panel.x + 60, panel.y + 100,
                                    panel.w - 120, 120),
                        color=ui.INK_SOFT, line_height=24, align="center")
        ui.text(surf, self._font_cached(14),
                "引擎接入 game/engine/modes.py 后即可开�?,
                (panel.centerx, 432), ui.INK_FAINT, anchor="center")
        self.btn_retry.draw(surf)
        self.btn_placeholder_back.draw(surf)


__all__ = ["SurvivalHubScreen", "SurvivalScreen"]

