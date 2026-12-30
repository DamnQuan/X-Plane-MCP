"""Entry point: build config + router and run the stdio MCP loop."""

import io
import sys

from .config import Config
from .server import McpServer
from .tools import TOOLS, ToolRouter


def main(stdin=None, stdout=None):
    config = Config()
    router = ToolRouter(config)
    try:
        McpServer(TOOLS, router,
                  stdin=stdin if stdin is not None else io.TextIOWrapper(sys.stdin.buffer, encoding="utf-8"),
                  stdout=stdout if stdout is not None else io.TextIOWrapper(sys.stdout.buffer, encoding="utf-8", newline="\n"),
                  ).serve()
    finally:
        router.close()


if __name__ == "__main__":
    main()
