// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QJsonObject>
#include <functional>

// The clock for an assistant, like Claude, over the Model Context Protocol. It can only read.
namespace Mcp
{
// The answer to one message; empty when it asks for none. load() gives the state of the service, empty when it doesn't answer.
QJsonObject answer(const QJsonObject &message, const std::function<QJsonObject()> &load);
int serve(); // a message in each line of the input, an answer in each line of the output
}
