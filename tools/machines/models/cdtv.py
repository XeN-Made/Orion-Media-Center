# ORION Media Center - The CDTV: a black deck by the makers of the Amiga.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later

from machines import cdi

VIEW, LIGHT = cdi.VIEW, dict(cdi.LIGHT, rim=2.4, key=2.4, top=2.2, fill=2.6, front=1.8)


def build(k):
    return cdi.deck(k, '#1b1c1f', 'CDTV', 'Commodore Interactive Multimedia')
