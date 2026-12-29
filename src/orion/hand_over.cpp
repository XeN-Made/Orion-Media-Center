// ORION Media Center - A start, a removal or an update handed to the launch helper.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/hand_over.hpp"

#include "core/save_file.hpp"
#include "core/saver.hpp"
#include "platform/ps5/system.hpp"

#include <cstdio>
#include <utility>

namespace hui::orion
{

namespace
{

constexpr std::size_t kMaxState = 256u << 20;
constexpr std::size_t kMaxHelper = 4u << 20;

bool copy_state(const std::string &from, const std::string &to)
{
    std::string bytes;
    return from == to ||
           (save::read_file(from, &bytes, kMaxState) && save::write_atomic(to, bytes).empty());
}

HandOver::Outcome carry_out(const HandOver::Load &load)
{
    using Is = HandOver::Is;
    HandOver::Outcome outcome;
    const auto failed = [&outcome](Is is)
    {
        outcome.is = is;
        return outcome;
    };
    std::string helper;
    if (!save::read_file(load.helper, &helper, kMaxHelper) || helper.empty())
        return failed(Is::no_helper);
    if (!copy_state(load.state, load.state_to))
        return failed(Is::no_state);
    for (const HandOver::File &file : load.files)
    {
        if (!save::write_atomic(file.path, file.text).empty())
        {
            outcome.file = file.path;
            return failed(Is::no_file);
        }
    }
    const std::string request = load.state_dir + "/launch-request.txt";
    if (!save::write_atomic(request, load.request).empty())
        return failed(Is::no_request);
    outcome.before = HelperWatch::look_before(load.state_dir, load.app_dir);
    outcome.error = sys::send_payload(helper, kLoaderPort);
    if (outcome.error == 0)
        return outcome;
    // Should a helper come up all the same, it finds nothing to do.
    std::remove(request.c_str());
    return failed(Is::no_loader);
}

} // namespace

void HandOver::begin(Load load)
{
    now_ = std::make_shared<Shared>();
    save::errand(
        [load = std::move(load), shared = now_]()
        {
            shared->outcome = carry_out(load);
            shared->done.store(true, std::memory_order_release);
        });
}

bool HandOver::under_way() const
{
    return now_ && !now_->done.load(std::memory_order_acquire);
}

std::optional<HandOver::Outcome> HandOver::take()
{
    if (!now_ || under_way())
        return std::nullopt;
    return std::move(std::exchange(now_, nullptr)->outcome);
}

} // namespace hui::orion
