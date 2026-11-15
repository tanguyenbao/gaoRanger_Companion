"""The robot's help text = its codebook: command id = 0-based line index, A/B/C = choose one, <word = free text. Append only."""
from __future__ import annotations

ROBOT_HELP = (
    "JOINT BASE/SHOULDER/ELBOW/FOREARM/WRIST/TOOL <degrees\n"
    "GRIPPER OPEN/CLOSE\n"
    "HOME\n"
    "GAME CHESS/XIANGQI\n"
    "SIDE WHITE/BLACK/BOTH/NONE\n"
    "MOVE <squares_like_e2e4_in_chess_or_h2e2_in_xiangqi_(xiangqi_files_a-i_left_to_right_ranks_0-9_Red_starts_at_rank_0_cannons_b2_h2)\n"
    "ROBOTMOVE\n"
    "NEWGAME\n"
    "STATE\n"
)

JOINT_NAMES = ("BASE", "SHOULDER", "ELBOW", "FOREARM", "WRIST", "TOOL")   # same order as the arm's joints J1..J6
SIDE_NAMES = {"WHITE": "White", "BLACK": "Black", "BOTH": "Both (engine vs engine)", "NONE": "None (manual)"}
