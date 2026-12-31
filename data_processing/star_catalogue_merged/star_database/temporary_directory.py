# -*- coding: utf-8 -*-
# temporary_directory.py

"""
Class to create a temporary working directory, and clean up its contents afterwards.
"""

import hashlib
import os
import shutil
import time

from types import TracebackType
from typing import Optional, Type


class TemporaryDirectory:
    """
    Class to create a temporary working directory, and clean up its contents afterwards.
    """

    def __init__(self) -> None:
        """
        Create a new temporary working directory in /tmp, with a unique name.
        :return:
            None
        """

        # Create a random hex id to use in the filename of the temporary directory
        key_string: str = str(time.time())
        uid: str = hashlib.md5(key_string.encode()).hexdigest()

        # Create temporary working directory
        identifier: str = uid[:32]
        id_string: str = "starcharter_{:d}_{}".format(os.getpid(), identifier)
        tmp_dir: str = os.path.join("/tmp", id_string)
        os.makedirs(name=tmp_dir, mode=0o700, exist_ok=True)

        self.tmp_dir: Optional[str] = str(tmp_dir)

    def __enter__(self) -> "TemporaryDirectory":
        """
        Called at the start of a with block

        :return:
            This TemporaryDirectory instance.
        """
        return self

    def __del__(self) -> None:
        """
        Destructor
        :return:
            None
        """
        self.clean_up()

    def clean_up(self) -> None:
        """
        Clean up temporary directory
        :return:
            None
        """
        # Iteratively delete temporary directory and all its contents
        if self.tmp_dir is not None:
            shutil.rmtree(self.tmp_dir)
            self.tmp_dir = None

    def __exit__(self, exc_type: Optional[Type[BaseException]], exc_val: Optional[BaseException],
                 exc_tb: Optional[TracebackType]) -> None:
        """
        Called at the end of a with block

        :param exc_type:
            The type of any exception raised within the with block, or None.
        :param exc_val:
            Any exception raised within the with block, or None.
        :param exc_tb:
            The traceback of any exception raised within the with block, or None.
        :return:
            None
        """
        self.clean_up()
