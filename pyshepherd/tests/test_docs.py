"""The API documentation (docs/) keeps up with the backend: every action address of defines_shepherd.h is in the
actions reference. Needs only pytest (the docs workflow runs it before building the site)."""

import os
import re

REPO_ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
BACKEND_DEFINES = os.path.join(REPO_ROOT, 'Shepherd', 'Source', 'defines_shepherd.h')
ACTIONS_DOC = os.path.join(REPO_ROOT, 'docs', 'reference', 'actions.md')


def test_every_action_is_documented():
    with open(BACKEND_DEFINES) as f:
        addresses = set(re.findall(r'#define ACTION_ADDRESS_\w+ "(/\w+/\w+)"', f.read()))
    assert '/clip/play' in addresses  # The header was read
    with open(ACTIONS_DOC) as f:
        documented = set(re.findall(r'`(/\w+/\w+)`', f.read()))
    missing = sorted(addresses - documented)
    assert not missing, 'Not in docs/reference/actions.md: {}'.format(', '.join(missing))
    unknown = sorted(documented - addresses)
    assert not unknown, 'In docs/reference/actions.md but not in defines_shepherd.h: {}'.format(', '.join(unknown))
