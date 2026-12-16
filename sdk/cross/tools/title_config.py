"""Read the title fields shared by the preparation script and CMake."""
import argparse
from pathlib import Path
import re
import tomllib


def read_title_config(path):
    try:
        xbe = tomllib.loads(path.read_text(encoding='utf-8')).get('xbe')
        if not isinstance(xbe, dict):
            raise ValueError('missing [xbe] table')
        partitions = xbe.get('partitions')
        if type(partitions) is not int or not 1 <= partitions <= 256:
            raise ValueError('[xbe].partitions must be an integer between 1 and 256')
        image = xbe.get('path')
        if not isinstance(image, str) or not re.fullmatch(r'assets/[^/\\;\r\n:]+\.xbe', image, re.IGNORECASE):
            raise ValueError('[xbe].path must name an XBE directly under assets/')
        return image, partitions
    except (OSError, ValueError) as exc:
        raise ValueError(f'{path}: {exc}') from exc


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('config', type=Path)
    args = parser.parse_args()
    try:
        print(*read_title_config(args.config), sep='\n')
    except ValueError as exc:
        parser.exit(1, f'{exc}\n')
