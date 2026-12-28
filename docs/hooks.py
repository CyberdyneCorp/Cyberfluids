"""MkDocs hook: point links that leave docs/ at the file on GitHub.

The same Markdown is read on GitHub, where `../src/capi.cpp` works, and on the site,
where only docs/ is published. A link to a file that does not exist fails the build.
"""

import posixpath
import re
from pathlib import Path

from mkdocs.exceptions import PluginError

ROOT = Path(__file__).resolve().parent.parent
LINK = re.compile(r"(?<=\]\()(\.\./[^)#\s]+)(#[^)\s]*)?(?=\))")


def on_page_markdown(markdown, page, config, **_):
    folder = posixpath.dirname(page.file.src_uri)

    def rewrite(match):
        target = posixpath.normpath(posixpath.join("docs", folder, match[1]))
        if target.startswith("docs/"):
            return match[0]
        path = ROOT / target
        if target.startswith("..") or not path.exists():
            raise PluginError(f"{page.file.src_uri}: broken link to {match[1]}")
        kind = "tree" if path.is_dir() else "blob"
        return f"{config.repo_url.rstrip('/')}/{kind}/main/{target}{match[2] or ''}"

    return LINK.sub(rewrite, markdown)
