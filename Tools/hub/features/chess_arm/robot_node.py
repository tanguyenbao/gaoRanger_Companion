"""The robot arm as a Node: runs the codebook commands on the game controller (which lives on the UI thread).

The Node thread calls `execute`; it hands the work to the UI thread and waits for the answer, so the controller never
runs on two threads. Replies are immediate: an arm movement is only started, `STATE` tells when it is over.
"""
from __future__ import annotations

import queue
import threading
from collections.abc import Callable

from core.codebook import decode_payload, encode_text_command, parse_help, split_batch_text
from core.robot_help import JOINT_NAMES, ROBOT_HELP, SIDE_NAMES
from features.chess_arm.chess_arm_controller import CHESS_ARM_GAME_TYPES, ChessArmController

UI_ANSWER_TIMEOUT_S = 5.0
EVENT_QUEUE_LENGTH = 16
STATE_IDLE = 0
STATE_MOVING = 1
STATE_THINKING = 2


class RobotNode:
    def __init__(self, controller: ChessArmController, post_to_ui: Callable[[Callable[[], None]], None]) -> None:
        self._controller = controller
        self._post_to_ui = post_to_ui
        self.events: queue.Queue[str] = queue.Queue(maxsize=EVENT_QUEUE_LENGTH)   # moves reported to the Center by the Node thread
        controller.announce_listener = self._announce

    def _announce(self, text: str) -> None:
        try:
            self.events.put_nowait(text)
        except queue.Full:
            pass   # nobody is listening (no Center connected): old reports are not worth keeping

    def snapshot(self) -> dict:
        return {}

    def execute(self, command_name: str, arguments: list[str]) -> bytes:
        """Called from the Node thread. Raises ValueError when the command cannot be done (the Center sees `node error`)."""
        answer: list = []
        done = threading.Event()

        def run_on_ui() -> None:
            try:
                answer.append(self._run(command_name, arguments))
            except ValueError as error:
                answer.append(error)
            done.set()

        self._post_to_ui(run_on_ui)
        if not done.wait(UI_ANSWER_TIMEOUT_S):
            raise ValueError("the robot window did not answer")
        if isinstance(answer[0], ValueError):
            raise answer[0]
        return answer[0]

    def run_here(self, command_name: str, arguments: list[str]) -> bytes:
        """Runs a command right now. Only for the UI thread (the typed test command)."""
        return self._run(command_name, arguments)

    def _run(self, command_name: str, arguments: list[str]) -> bytes:
        controller = self._controller
        if command_name == "STATE":
            # 3 bytes: activity (0 idle, 1 arm moving, 2 engine thinking), side to move (0 white/red, 1 black), game over (0/1)
            return bytes([_activity(controller.state), 0 if controller.chess_arm_white_to_move() else 1,
                          1 if controller.chess_arm_game_is_over() else 0])
        if command_name == "GAME":
            controller.chess_arm_set_game_type(CHESS_ARM_GAME_TYPES[0 if arguments[0] == "CHESS" else 1])
            controller.chess_arm_new_game()
        elif command_name == "SIDE":
            controller.chess_arm_set_robot_side(SIDE_NAMES[arguments[0]])
        elif command_name == "NEWGAME":
            controller.chess_arm_new_game()
        elif command_name == "JOINT":
            try:
                degrees = float(arguments[1].replace(",", "."))
            except ValueError:
                raise ValueError(f"'{arguments[1]}' is not a number of degrees") from None
            controller.chess_arm_move_joint(JOINT_NAMES.index(arguments[0]), degrees)
        elif command_name == "GRIPPER":
            controller.chess_arm_set_gripper(arguments[0] == "OPEN")
        elif command_name == "HOME":
            controller.chess_arm_go_home()
        elif command_name == "MOVE":
            controller.chess_arm_play_person_move(arguments[0])
        elif command_name == "ROBOTMOVE":
            controller.chess_arm_play_robot_move()
        else:
            raise ValueError(f"the robot has no command {command_name}")
        controller.state_listener()
        return b""


def _activity(state: str) -> int:
    return {"moving": STATE_MOVING, "thinking": STATE_THINKING}.get(state, STATE_IDLE)


def apply_robot_text_command(node: RobotNode, text: str) -> str:
    """Runs typed commands through the real codebook path on the UI thread (no board needed). Returns what to log.

    Several commands may be typed at once, separated by `;` (or newlines), e.g. a dance:
    `JOINT BASE 40; JOINT BASE -40; JOINT BASE 40; HOME`. Arm movements are queued and played one after another."""
    commands = parse_help(ROBOT_HELP)
    results = []
    for single_text in split_batch_text(text):
        try:
            payload = encode_text_command(commands, single_text)
            command, arguments = decode_payload(commands, payload)
            reply = node.run_here(command.name, arguments)
            results.append(f"{single_text.upper()} -> {payload.hex(' ')}" + (f" = {reply.hex(' ')}" if reply else ""))
        except ValueError as error:
            results.append(f"{single_text.upper()} -> lỗi: {error}")
    if not results:
        raise ValueError("Lệnh rỗng")
    return "\n".join(results)
