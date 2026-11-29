"""Validate workflow inputs and emit one version used by all release jobs."""
import os
import re


def release_metadata(version: str, channel: str, run_number: str) -> dict[str, str]:
    if not re.fullmatch(r"(?:0|[1-9]\d*)\.(?:0|[1-9]\d*)\.(?:0|[1-9]\d*)", version):
        raise ValueError("版本号必须是 MAJOR.MINOR.PATCH，例如 0.2.0，不要加 v 或 dev 后缀")
    if channel not in {"dev", "releases"}:
        raise ValueError("发布类型必须是 dev 或 releases")
    if not re.fullmatch(r"[1-9]\d*", run_number):
        raise ValueError("无效的工作流运行编号")
    full = f"{version}-dev.{run_number}" if channel == "dev" else version
    return {"version": full, "tag": f"v{full}", "prerelease": str(channel == "dev").lower()}


if __name__ == "__main__":
    result = release_metadata(os.environ["INPUT_VERSION"], os.environ["INPUT_CHANNEL"], os.environ["GITHUB_RUN_NUMBER"])
    with open(os.environ["GITHUB_OUTPUT"], "a", encoding="utf-8") as output:
        for key, value in result.items():
            output.write(f"{key}={value}\n")
    print(f"Preparing {result['tag']} (prerelease={result['prerelease']})")
