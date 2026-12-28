// ORION Media Center - What the SMB library's errors mean: a file refused, or the server gone.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string_view>

namespace hui
{

// The connection itself broke off, as libsmb2 says it in sentences of its
// own: "smb2_service failed with : Read from socket failed, errno:54. Closing
// socket.".
bool smb_broke_off(std::string_view error);

// No connection came about: the PC is on and shares no folders ("Socket
// connect failed with 61"), or there is no way to it from here. (One that is
// off gives no answer: "Timeout expired and no connection exists".)
bool smb_not_reached(std::string_view error);

// The PC or the NAS has gone from the connection: that, or an answer that
// never came, or one that says it was started again. Whatever else is asked
// over the connection waits for its answer as long again and gets none; a
// file it would not hand over ("STATUS_ACCESS_DENIED") says nothing of the
// kind. Nothing said at all counts as gone.
bool smb_server_gone(std::string_view error);

// The drive has no file of that name.
bool smb_no_such_file(std::string_view error);

} // namespace hui
