# ORION Media Center - A disc player for the systems without a picture of their own.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later

from machines import cdi

VIEW, LIGHT = cdi.VIEW, dict(cdi.LIGHT, rim=2.2, key=2.0, top=1.9, fill=2.2, front=1.4)


def build(k):
    return cdi.deck(k, '#26272b', '', '')
