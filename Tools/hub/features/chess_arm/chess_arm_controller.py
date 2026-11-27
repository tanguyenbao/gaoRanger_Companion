"""Feature: the robot arm plays chess or xiangqi with a built-in engine, and also obeys single-joint commands. No Qt in here.

The UI gives two callbacks: `post_to_ui` (runs a function on the UI thread, used to bring worker-thread results back)
and `log` (appends a line to the log panel).

Squares are integers in both games (chess: python-chess square, xiangqi: rank * 9 + file), so selection, highlights and
the arm animation are shared. "White" in the robot-side list means Red when xiangqi is on the table.
"""
from __future__ import annotations

import threading
from typing import Callable

import chess
import numpy as np

from adapters.glyph_bitmap import glyph_bitmap_render
from core.arm_model import ARM_JOINT_LIMITS_DEG, ARM_JOINT_NAMES, ArmGeometry, arm_model_home_joints
from core.arm_visual import ARM_GRIPPER_OPEN_MM
from core.chess_motion import ChessMotionError, MotionEvent, MotionSegment, chess_motion_plan, xiangqi_motion_plan
from core.chess_pieces import CHESS_PIECE_HEIGHT_MM
from core.chess_world import ChessWorld
from core.chess_search import chess_search_choose
from core.gemini_prompt import chess_move_from_text
from core.world_scene import WorldScene, world_scene_build, world_scene_tool_position
from core.xiangqi_board import XIANGQI_DISC_HEIGHT_MM, XIANGQI_PIECE_CHARS
from core.xiangqi_notation import xiangqi_notation_find_move, xiangqi_notation_piece_name, xiangqi_notation_vietnamese
from core.xiangqi_rules import (XiangqiMove, XiangqiPosition, xiangqi_rules_in_check,
                                xiangqi_rules_legal_moves, xiangqi_rules_move_from_text, xiangqi_rules_play,
                                xiangqi_rules_start, xiangqi_rules_winner)
from core.xiangqi_scene import xiangqi_scene_build
from core.xiangqi_search import xiangqi_search_choose
from core.xiangqi_world import XiangqiWorld

CHESS_ARM_GAME_TYPES = ("Chess", "Xiangqi (Cờ tướng)")
CHESS_ARM_ROBOT_SIDES = ("Black", "White", "Both (engine vs engine)", "None (manual)")
_HIGHLIGHT_RGB = (0.45, 0.62, 0.95)
_SELECTED_RGB = (0.96, 0.82, 0.40)
_CAPTURE_RGB = (0.93, 0.50, 0.50)
_PICK_HEIGHTS_MM = (70.0, 45.0, 22.0)
_PICK_RADIUS_MM = 15.0
_XIANGQI_PICK_HEIGHT_MM = XIANGQI_DISC_HEIGHT_MM / 2
_GLYPH_CELLS = 18
_JOINT_SPEED_DEG_S = 60.0       # single-joint moves from Node commands
_GRIPPER_SECONDS = 0.4
POSE_QUEUE_LIMIT = 32            # JOINT / GRIPPER / HOME steps that may wait behind the one being played
_GRIPPER_CLOSED_MM = 4.0


def _smoothstep(fraction: float) -> float:
    return fraction * fraction * (3.0 - 2.0 * fraction)


class ChessArmController:
    """Game state, arm animation, the engine that plays the robot side."""

    def __init__(self, post_to_ui: Callable[[Callable[[], None]], None], log: Callable[[str], None]) -> None:
        self._post_to_ui = post_to_ui
        self._log = log
        self.geometry = ArmGeometry()
        self.world = ChessWorld()
        self.board = chess.Board()
        self.san_history: list[str] = []
        self.game_type = CHESS_ARM_GAME_TYPES[0]
        self.xiangqi_world = XiangqiWorld()
        self.xiangqi_position: XiangqiPosition = xiangqi_rules_start()
        self.xiangqi_history: list[str] = []
        self._xiangqi_glyphs: dict[tuple[str, bool], tuple[str, ...]] | None = None
        self.announce_listener: Callable[[str], None] | None = None   # told in words about every move (the Node sends it to the Center)
        self._announce_user_moves = True
        self.state_listener: Callable[[], None] = lambda: None   # the UI re-reads game type and robot side from here
        self.robot_side = CHESS_ARM_ROBOT_SIDES[0]
        self.speed = 1.0
        self.joints = arm_model_home_joints()
        self.gripper_mm = ARM_GRIPPER_OPEN_MM
        self.state = "idle"                    # idle, thinking or moving
        self._segments: list[MotionSegment] = []
        self._segment_index = 0
        self._segment_time = 0.0
        self._pose_queue: list[tuple] = []     # JOINT / GRIPPER / HOME commands that arrived while the arm was moving
        self._highlights: dict[int, tuple] = {}
        self._last_move_squares: tuple[int, ...] = ()
        self._selected: int | None = None
        self._targets: dict[int, chess.Move | XiangqiMove] = {}
        self._generation = 0                   # bumped on a new game so stale engine answers are ignored
        self._auto_blocked = False
        self._status_note = ""
        self.chess_arm_new_game()

    # ---------------------------------------------------------------- game
    def chess_arm_is_chess(self) -> bool:
        """True while the chess set is on the table (False: xiangqi)."""
        return self.game_type == CHESS_ARM_GAME_TYPES[0]

    def chess_arm_set_game_type(self, game_type: str) -> None:
        """Swap the board on the table. Switching starts that game from its initial position."""
        if game_type not in CHESS_ARM_GAME_TYPES or game_type == self.game_type:
            return
        self.game_type = game_type
        self.chess_arm_new_game()

    def _is_game_over(self) -> bool:
        if self.chess_arm_is_chess():
            return self.board.is_game_over()
        return xiangqi_rules_winner(self.xiangqi_position) is not None

    def _red_or_white_to_move(self) -> bool:
        return self.board.turn == chess.WHITE if self.chess_arm_is_chess() else self.xiangqi_position.red_to_move

    def _active_world(self) -> ChessWorld | XiangqiWorld:
        return self.world if self.chess_arm_is_chess() else self.xiangqi_world

    def chess_arm_new_game(self) -> None:
        """Reset the board and send the arm home. The robot's own side ends up nearest to the arm."""
        self._generation += 1
        flipped = self.robot_side != "White"  # black stands nearest to the arm unless the robot plays white / red
        if self.chess_arm_is_chess():
            self.board = chess.Board()
            self.san_history = []
            self.world.reset(self.board, black_near_robot=flipped)
            first_mover = "White"
        else:
            self.xiangqi_position = xiangqi_rules_start()
            self.xiangqi_history = []
            self.xiangqi_world.reset(self.xiangqi_position, flipped=flipped)
            first_mover = "Red"
        self.joints = arm_model_home_joints()
        self.gripper_mm = ARM_GRIPPER_OPEN_MM
        self._segments = []
        self._pose_queue = []
        self._last_move_squares = ()
        self._clear_selection()
        self._auto_blocked = False
        self._status_note = ""
        self.state = "idle"
        self._log(f"New {'chess' if self.chess_arm_is_chess() else 'xiangqi'} game. {first_mover} moves first.")
        self._maybe_auto_play()

    def chess_arm_set_robot_side(self, side: str) -> None:
        """Choose which colour(s) the robot engine plays ('Red' is the xiangqi name of 'White')."""
        self.robot_side = "White" if side == "Red" else side
        self._auto_blocked = False
        self._maybe_auto_play()

    def chess_arm_submit_move_text(self, text: str) -> bool:
        """Play a move typed by the user (chess: UCI e2e4 or SAN Nf3; xiangqi: ICCS h2e2). Returns True when accepted."""
        if self.state != "idle":
            self._log("The arm is busy, wait for it to finish.")
            return False
        if self._is_game_over():
            self._log("The game is over. Start a new game.")
            return False
        if self.chess_arm_is_chess():
            move = chess_move_from_text(text.strip(), self.board)
        else:
            move = (xiangqi_rules_move_from_text(text, self.xiangqi_position)
                    or xiangqi_notation_find_move(text, self.xiangqi_position))
        if move is None:
            self._log(f"'{text.strip()}' is not a legal move here.")
            return False
        self._auto_blocked = False
        return self._start_move(move, "You")

    def chess_arm_click_ray(self, origin: np.ndarray, direction: np.ndarray) -> None:
        """The user clicked the 3D view: find the square (or piece) under the ray and handle it."""
        if direction[2] >= 0:
            return
        ground_hit = origin + (0.0 - origin[2]) / direction[2] * direction
        if not self.chess_arm_is_chess():
            self._click_ray_xiangqi(origin, direction, ground_hit)
            return
        ground_square = self.world.square_at(ground_hit[0], ground_hit[1])
        if self._selected is not None and ground_square in self._targets:
            self.chess_arm_click_square(ground_square)  # a lit tile wins over a piece standing in front of it
            return
        for height in (*_PICK_HEIGHTS_MM, 0.0):
            t = (height - origin[2]) / direction[2]
            hit = origin + t * direction
            square = self.world.square_at(hit[0], hit[1])
            if square is None:
                continue
            piece = self.world.piece_on(square)
            on_body = (piece is not None and CHESS_PIECE_HEIGHT_MM[piece.kind] >= height
                       and np.hypot(hit[0] - piece.x_mm, hit[1] - piece.y_mm) <= _PICK_RADIUS_MM)
            if height == 0.0 or on_body:
                self.chess_arm_click_square(square)
                return

    def _click_ray_xiangqi(self, origin: np.ndarray, direction: np.ndarray, ground_hit: np.ndarray) -> None:
        ground_square = self.xiangqi_world.square_at(ground_hit[0], ground_hit[1])
        if self._selected is not None and ground_square in self._targets:
            self.chess_arm_click_square(ground_square)  # a lit crossing wins over a disc standing in front of it
            return
        t = (_XIANGQI_PICK_HEIGHT_MM - origin[2]) / direction[2]
        hit = origin + t * direction
        square = self.xiangqi_world.square_at(hit[0], hit[1])
        if square is not None:
            self.chess_arm_click_square(square)
        else:
            self._clear_selection()

    def chess_arm_click_square(self, square: int) -> None:
        """First click selects a piece of the side to move, a click on a lit square plays the move."""
        if self.state != "idle" or self._is_game_over():
            return
        if self._selected is not None and square in self._targets:
            move = self._targets[square]
            self._auto_blocked = False
            self._start_move(move, "You")
            return
        if square != self._selected and self._select_piece(square):
            self._refresh_highlights()
        else:
            self._clear_selection()

    def _select_piece(self, square: int) -> bool:
        """Select the piece of the side to move on this square and collect its legal targets."""
        targets: dict[int, chess.Move | XiangqiMove] = {}
        if self.chess_arm_is_chess():
            piece = self.board.piece_at(square)
            if piece is None or piece.color != self.board.turn:
                return False
            for move in self.board.legal_moves:
                if move.from_square == square and move.promotion in (None, chess.QUEEN):
                    targets[move.to_square] = move
        else:
            symbol = self.xiangqi_position.grid[square]
            if symbol is None or symbol.isupper() != self.xiangqi_position.red_to_move:
                return False
            for move in xiangqi_rules_legal_moves(self.xiangqi_position):
                if move.from_square == square:
                    targets[move.to_square] = move
        self._selected = square
        self._targets = targets
        return True

    def _clear_selection(self) -> None:
        self._selected = None
        self._targets = {}
        self._refresh_highlights()

    def _is_capture(self, move: chess.Move | XiangqiMove) -> bool:
        if self.chess_arm_is_chess():
            return self.board.is_capture(move)
        return self.xiangqi_position.grid[move.to_square] is not None

    def _refresh_highlights(self) -> None:
        highlights: dict[int, tuple] = {square: _HIGHLIGHT_RGB for square in self._last_move_squares}
        if self._selected is not None:
            highlights[self._selected] = _SELECTED_RGB
            for square, move in self._targets.items():
                highlights[square] = _CAPTURE_RGB if self._is_capture(move) else _SELECTED_RGB
        self._highlights = highlights

    def chess_arm_request_robot_move(self) -> None:
        """Let the engine play the side to move, now."""
        if self.state != "idle":
            self._log("The arm is busy, wait for it to finish.")
            return
        if self._is_game_over():
            self._log("The game is over. Start a new game.")
            return
        self._auto_blocked = False
        self._start_thinking()

    # ------------------------------------------------- Node commands (raise ValueError instead of only logging)
    def chess_arm_white_to_move(self) -> bool:
        """True when White (chess) or Red (xiangqi) is to move."""
        return self._red_or_white_to_move()

    def chess_arm_game_is_over(self) -> bool:
        return self._is_game_over()

    def chess_arm_play_person_move(self, text: str) -> None:
        """The person's move, sent as a command. The engine then answers by itself when it plays the other side."""
        self._require_idle()
        if self._is_game_over():
            raise ValueError("the game is over")
        self._announce_user_moves = False   # the one who sent the command already knows this move; only the answer is reported
        try:
            accepted = self.chess_arm_submit_move_text(text)
        finally:
            self._announce_user_moves = True
        if not accepted:
            raise ValueError(f"'{text}' is not a legal move here")

    def chess_arm_play_robot_move(self) -> None:
        self._require_idle()
        if self._is_game_over():
            raise ValueError("the game is over")
        self.chess_arm_request_robot_move()

    def chess_arm_move_joint(self, joint_index: int, degrees: float) -> None:
        """Turn one joint to an absolute angle (degrees) inside its limits. While the arm is moving the turn is queued."""
        low, high = ARM_JOINT_LIMITS_DEG[joint_index]
        if not low <= degrees <= high:
            raise ValueError(f"{ARM_JOINT_NAMES[joint_index]} must stay between {low:.0f} and {high:.0f} degrees")
        self._run_or_queue_pose(("joint", joint_index, degrees))

    def chess_arm_set_gripper(self, open_gripper: bool) -> None:
        self._run_or_queue_pose(("gripper", open_gripper))

    def chess_arm_go_home(self) -> None:
        self._run_or_queue_pose(("home",))

    def _run_or_queue_pose(self, pose_step: tuple) -> None:
        """A batch of commands (`JOINT BASE 40`, `JOINT BASE -40`, ...) arrives faster than the arm moves: the steps wait in a
        queue and play one after another, so a dance can be sent in one go. The engine thinking still refuses (it is not a pose)."""
        if self.state == "idle":
            self._start_pose_step(pose_step)
        elif self.state == "moving":
            if len(self._pose_queue) >= POSE_QUEUE_LIMIT:
                raise ValueError("too many queued movements")
            self._pose_queue.append(pose_step)
        else:
            raise ValueError("the arm is busy")

    def _start_pose_step(self, pose_step: tuple) -> None:
        if pose_step[0] == "joint":
            _, joint_index, degrees = pose_step
            target = self.joints.copy()
            target[joint_index] = np.radians(degrees)
            self._start_pose_motion(target, self.gripper_mm, f"{ARM_JOINT_NAMES[joint_index]} to {degrees:.0f}°")
        elif pose_step[0] == "gripper":
            open_gripper = pose_step[1]
            self._start_pose_motion(self.joints.copy(), ARM_GRIPPER_OPEN_MM if open_gripper else _GRIPPER_CLOSED_MM,
                                    "gripper " + ("opens" if open_gripper else "closes"))
        else:
            self._start_pose_motion(arm_model_home_joints(), self.gripper_mm, "going home")

    def _require_idle(self) -> None:
        if self.state != "idle":
            raise ValueError("the arm is busy")

    def _start_pose_motion(self, target_joints: np.ndarray, gripper_end_mm: float, label: str) -> None:
        """One straight joint-space move (no piece is carried), played by the same tick as a chess move."""
        largest_turn_deg = float(np.max(np.abs(np.degrees(target_joints - self.joints))))
        duration_s = max(_GRIPPER_SECONDS, largest_turn_deg / _JOINT_SPEED_DEG_S)
        self._segments = [MotionSegment(np.array([self.joints, target_joints]), duration_s, self.gripper_mm, gripper_end_mm, label)]
        self._segment_index, self._segment_time = 0, 0.0
        self.state = "moving"

    def _robot_plays_turn(self) -> bool:
        """True when the engine is the one to move now."""
        if self._is_game_over():
            return False
        turn_is_white = self._red_or_white_to_move()
        return (self.robot_side == CHESS_ARM_ROBOT_SIDES[2]
                or (self.robot_side == "White" and turn_is_white)
                or (self.robot_side == "Black" and not turn_is_white))

    # --------------------------------------------------------------- engine
    def _start_thinking(self) -> None:
        self.state = "thinking"
        generation = self._generation
        if self.chess_arm_is_chess():
            board_copy = self.board.copy()
            search = lambda: chess_search_choose(board_copy)  # noqa: E731
        else:
            position_copy = XiangqiPosition(list(self.xiangqi_position.grid), self.xiangqi_position.red_to_move)
            search = lambda: xiangqi_search_choose(position_copy)  # noqa: E731

        def work() -> None:
            choice = search()
            self._post_to_ui(lambda: self._on_engine_move(generation, choice))

        threading.Thread(target=work, daemon=True).start()

    def _on_engine_move(self, generation: int, choice: tuple[chess.Move | XiangqiMove, int] | None) -> None:
        if generation != self._generation or self.state != "thinking":
            return
        self.state = "idle"
        if choice is None:
            self._auto_blocked = True
            self._log("The engine has no legal move.")
            return
        move = choice[0]
        if not self._start_move(move, "Robot", robot=True):
            self._auto_blocked = True

    def _maybe_auto_play(self) -> None:
        if self.state != "idle" or self._auto_blocked or not self._robot_plays_turn():
            return
        self._start_thinking()

    # ---------------------------------------------------------------- moves
    def _start_move(self, move: chess.Move | XiangqiMove, who: str, robot: bool = False) -> bool:
        chess_game = self.chess_arm_is_chess()
        try:
            if chess_game:
                segments = chess_motion_plan(self.world, self.board, move, self.geometry, self.joints, self.gripper_mm)
            else:
                segments = xiangqi_motion_plan(self.xiangqi_world, move, self.geometry, self.joints, self.gripper_mm)
        except ChessMotionError as failure:
            self._log(f"Cannot play {move.uci() if chess_game else move.iccs()}: {failure}")
            return False
        description = self._describe_move(move)
        if chess_game:
            san = self.board.san(move)
            number = self.board.fullmove_number
            prefix = f"{number}. " if self.board.turn == chess.WHITE else f"{number}... "
            self.board.push(move)
            self.san_history.append(san)
            text = f"{san}  ({move.uci()})"
        else:
            number = len(self.xiangqi_history) // 2 + 1
            prefix = f"{number}. " if self.xiangqi_position.red_to_move else f"{number}... "
            self.xiangqi_position = xiangqi_rules_play(self.xiangqi_position, move)
            self.xiangqi_history.append(move.iccs())
            text = move.iccs()
        self._last_move_squares = (move.from_square, move.to_square)
        self._clear_selection()
        self._log(f"{prefix}{text} by {who}")
        self._segments, self._segment_index, self._segment_time = segments, 0, 0.0
        self.state = "moving"
        if self.announce_listener is not None and (robot or self._announce_user_moves):
            self.announce_listener(self._move_report(description, robot))
        return True

    def _describe_move(self, move: chess.Move | XiangqiMove) -> str:
        """The move in words, on the position BEFORE it is played."""
        if self.chess_arm_is_chess():
            piece = self.board.piece_at(move.from_square)
            text = (f"{chess.piece_name(piece.piece_type)} from {chess.square_name(move.from_square)} to "
                    f"{chess.square_name(move.to_square)} (written {self.board.san(move)})")
            if self.board.is_capture(move):
                victim = self.board.piece_at(move.to_square)
                text += f", capturing a {chess.piece_name(victim.piece_type) if victim else 'pawn'}"
            return text
        grid = self.xiangqi_position.grid
        text = f"{xiangqi_notation_vietnamese(grid, move)} (ICCS {move.iccs()})"
        victim = grid[move.to_square]
        return text + (f", capturing a {xiangqi_notation_piece_name(victim)}" if victim else "")

    def _move_report(self, description: str, robot: bool) -> str:
        """One short report for the Center, on the position AFTER the move."""
        who = "The robot engine (you) played" if robot else "The person moved a piece by hand:"
        report = f"{who} {description}."
        if self._is_game_over():
            return f"{report} {self._game_over_text()}"
        if self._in_check():
            report += " It gives check."
        report += (" The robot answers next." if self._robot_plays_turn() else " It is the person's turn.")
        return report + self.COMMENTARY_NOTE

    # Told to the AI with every report. Overrides any default habit of reading moves aloud (this lives in the Node, not in the Center).
    COMMENTARY_NOTE = (" Style: you are the commentator of this game, not a player reading a score sheet. Do not recite the move or"
                       " the notation and never say 'you play X, I play Y'. Give one short spoken comment on what the move means:"
                       " its idea or threat, a capture, a check, a clever or risky or passive choice, a compliment or a light tease."
                       " If it is the robot's own move, comment on it in the first person without announcing it, and say nothing about the next answer.")

    def chess_arm_tick(self, seconds: float) -> bool:
        """Advance the animation. Returns True when the picture changed."""
        if self.state != "moving":
            return False
        segment = self._segments[self._segment_index]
        self._segment_time += seconds * self.speed
        fraction = min(1.0, self._segment_time / segment.duration_s)
        eased = _smoothstep(fraction)
        position = eased * (len(segment.joint_samples) - 1)
        lower = int(position)
        upper = min(lower + 1, len(segment.joint_samples) - 1)
        blend = position - lower
        self.joints = segment.joint_samples[lower] * (1.0 - blend) + segment.joint_samples[upper] * blend
        self.gripper_mm = segment.gripper_start_mm + (segment.gripper_end_mm - segment.gripper_start_mm) * eased
        self._status_note = segment.label
        if fraction >= 1.0:
            self.joints = segment.joint_samples[-1].copy()
            self.gripper_mm = segment.gripper_end_mm
            self._apply_event(segment.event)
            self._segment_index += 1
            self._segment_time = 0.0
            if self._segment_index >= len(self._segments):
                self._finish_move()
        return True

    def _apply_event(self, event: MotionEvent | None) -> None:
        if event is None:
            return
        world = self._active_world()
        if event.kind == "pick":
            world.pick(event.piece_id)
        elif event.kind == "drop":
            world.drop(event.piece_id, event.x_mm, event.y_mm, event.square)
        elif event.kind == "promote" and isinstance(world, ChessWorld):
            world.promote(event.piece_id, event.new_kind)

    def _finish_move(self) -> None:
        self.state = "idle"
        self._segments = []
        self._status_note = ""
        if self._is_game_over():
            self._log(self._game_over_text())
        elif self._in_check():
            self._log("Check.")
        if self._pose_queue:
            self._start_pose_step(self._pose_queue.pop(0))   # queued commands first, the engine answers after them
            return
        if not self._is_game_over():
            self._maybe_auto_play()

    def _in_check(self) -> bool:
        if self.chess_arm_is_chess():
            return self.board.is_check()
        return xiangqi_rules_in_check(self.xiangqi_position, self.xiangqi_position.red_to_move)

    def _game_over_text(self) -> str:
        if self.chess_arm_is_chess():
            outcome = self.board.outcome()
            reason = outcome.termination.name.replace("_", " ").lower() if outcome else "game over"
            return f"Game over: {self.board.result()} ({reason})."
        return f"Game over: {xiangqi_rules_winner(self.xiangqi_position)} wins (the other side has no legal move)."

    # ----------------------------------------------------------- read-outs
    def chess_arm_scene(self) -> WorldScene:
        """Meshes for the viewport."""
        if not self.chess_arm_is_chess():
            if self._xiangqi_glyphs is None:  # needs the Qt application, so it waits for the first xiangqi frame
                self._xiangqi_glyphs = {key: glyph_bitmap_render(character, _GLYPH_CELLS)
                                        for key, character in XIANGQI_PIECE_CHARS.items()}
            return xiangqi_scene_build(self.xiangqi_world, self.geometry, self.joints, self.gripper_mm,
                                       self._highlights, self._xiangqi_glyphs)
        return world_scene_build(self.world, self.geometry, self.joints, self.gripper_mm, self._highlights)

    def chess_arm_joint_text(self) -> list[str]:
        """One 'Name  +12.3 deg' line per joint."""
        return [f"{name}  {np.degrees(angle):+7.1f}°" for name, angle in zip(ARM_JOINT_NAMES, self.joints)]

    def chess_arm_tool_text(self) -> str:
        """Tool centre point and gripper opening."""
        x_mm, y_mm, z_mm = world_scene_tool_position(self.geometry, self.joints)
        return f"Tool  X {x_mm:6.1f}  Y {y_mm:6.1f}  Z {z_mm:6.1f} mm    Gripper {self.gripper_mm:4.1f} mm"

    def chess_arm_status_text(self) -> str:
        """Who is to move and what the arm is doing."""
        if self._is_game_over():
            if self.chess_arm_is_chess():
                return f"Game over  {self.board.result()}"
            return f"Game over  {xiangqi_rules_winner(self.xiangqi_position)} wins"
        white_name = "White" if self.chess_arm_is_chess() else "Red"
        turn = white_name if self._red_or_white_to_move() else "Black"
        if self.state == "thinking":
            return f"{turn} to move  -  the robot is thinking"
        if self.state == "moving":
            return f"Arm moving  -  {self._status_note}"
        return f"{turn} to move"
