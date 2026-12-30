"""Runtime configuration from environment variables."""

import os


class Config:
    """Plugin endpoint and OBS endpoint."""

    def __init__(self, env=None):
        env = env if env is not None else os.environ
        self.plugin_host = env.get("XPMCP_PLUGIN_HOST", "127.0.0.1")
        self.plugin_port = int(env.get("XPMCP_PLUGIN_PORT", "51700"))
        self.plugin_timeout = float(env.get("XPMCP_PLUGIN_TIMEOUT", "2.0"))
        self.plugin_retries = int(env.get("XPMCP_PLUGIN_RETRIES", "1"))

        self.obs_host = env.get("OBS_HOST", "")
        self.obs_port = int(env.get("OBS_PORT", "4455"))
        self.obs_password = env.get("OBS_PASSWORD", "")

    @property
    def obs_configured(self) -> bool:
        return bool(self.obs_host)
