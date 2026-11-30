// Copyright 2026 Matt Harrison
// SPDX-License-Identifier: Apache-2.0

#include "defs.h"
#include <cctype>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <string_view>

namespace
{
    bool view(spore_string_view_t input, std::string_view& output)
    {
        if (!input.data && input.size != 0)
            return false;
        output = input.data ? std::string_view(input.data, input.size) : std::string_view{};
        return output.find('\0') == std::string_view::npos;
    }

    bool validToken(std::string_view value)
    {
        if (value.empty() || value.find_first_of(":<>=\"'[]{}|") != std::string_view::npos)
            return false;
        for (unsigned char c : value)
            if (c < 128 && std::isspace(c))
                return false;
        // Match Unicode whitespace accepted by the Go API's previous validation.
        static constexpr std::string_view spaces[] = {
            "\xc2\x85", "\xc2\xa0", "\xe1\x9a\x80",
            "\xe2\x80\x80", "\xe2\x80\x81", "\xe2\x80\x82", "\xe2\x80\x83",
            "\xe2\x80\x84", "\xe2\x80\x85", "\xe2\x80\x86", "\xe2\x80\x87",
            "\xe2\x80\x88", "\xe2\x80\x89", "\xe2\x80\x8a", "\xe2\x80\xa8",
            "\xe2\x80\xa9", "\xe2\x80\xaf", "\xe2\x81\x9f", "\xe3\x80\x80"
        };
        for (auto space : spaces)
            if (value.find(space) != std::string_view::npos)
                return false;
        return true;
    }

    spore_stream_result_t prefix(spore_string_view_t handle,
                                spore_string_view_t token,
                                std::string& frame)
    {
        std::string_view h, t;
        if (!view(handle, h) || !view(token, t) || !validToken(h) || !validToken(t))
            return SPORE_STREAM_INVALID_ARGUMENT;
        frame = "~" + std::string(h) + ":" + std::string(t);
        return SPORE_STREAM_OK;
    }

    spore_stream_result_t send(spore_client_t* client, const std::string& frame)
    {
        return client ? client->client.sendRawChecked(frame.data(), frame.size())
                      : SPORE_STREAM_INVALID_ARGUMENT;
    }

    spore_string_view_t toView(std::string_view s)
    {
        return {s.data(), s.size()};
    }

    bool validField(std::string_view field)
    {
        return validToken(field) && field != "capture" && field != "cast" && field != "code" &&
               field != "what" && field != "ok" && field != "error" && field != "cancelled" &&
               field.substr(0, 6) != "spore.";
    }

    class StreamOpening : public spore::Message
    {
    public:
        bool configure(const spore_stream_option_t* options, size_t count)
        {
            std::set<std::string> seenFields;
            for (size_t i = 0; i < count; ++i)
            {
                const auto& option = options[i];
                std::string_view name, value;
                if (!view(option.name, name) || !validField(name))
                    return false;
                switch (option.kind)
                {
                    case SPORE_STREAM_OPTION_ARG:
                        if (!view(option.value, value))
                            return false;
                        addArg(name, value);
                        break;
                    case SPORE_STREAM_OPTION_FIELD:
                        if (!seenFields.emplace(name).second)
                            return false;
                        fields.emplace_back(name);
                        break;
                    case SPORE_STREAM_OPTION_FLAG:
                        if (name.front() == '~')
                            return false;
                        addFlag(name);
                        break;
                    default:
                        return false;
                }
            }
            for (const auto& field : fields)
                if (args.count(field))
                    return false;
            return !fields.empty();
        }

        void appendTo(std::string& frame) const
        {
            for (const auto& [key, value] : args)
            {
                // A bracket in a string must not swallow a following field declaration.
                if (value.empty() || value.find_first_of("[{") != std::string::npos)
                    frame += " " + key + "=" + quote(value);
                else
                    serializeArg(frame, key, value);
            }
            for (const auto& flag : flags)
                frame += " " + flag;
            for (const auto& field : fields)
                frame += " " + field + "=<<";
        }

        std::vector<std::string> fields;
    };
}

static spore_stream_result_t sendChunk(spore_client_t* client, spore_string_view_t handle,
                                       spore_string_view_t field, spore_string_view_t text)
{
    std::string frame;
    std::string_view contents;
    if (!client || prefix(handle, field, frame) != SPORE_STREAM_OK || !view(text, contents))
        return SPORE_STREAM_INVALID_ARGUMENT;
    frame += "<< ";
    for (char c : contents)
    {
        switch (c)
        {
            case '\\': frame += "\\\\"; break;
            case '\n': frame += "\\n"; break;
            case '\r': frame += "\\r"; break;
            case '\t': frame += "\\t"; break;
            default: frame += c; break;
        }
    }
    return send(client, frame);
}

static spore_stream_result_t sendClose(spore_client_t* client, spore_string_view_t handle,
                                       spore_string_view_t field)
{
    std::string frame;
    if (!client || prefix(handle, field, frame) != SPORE_STREAM_OK)
        return SPORE_STREAM_INVALID_ARGUMENT;
    return send(client, frame + ">>");
}

namespace spore
{
    Stream::Stream(std::string_view handle, std::string_view field, std::string_view text,
                   std::string_view command, std::string_view raw)
        : handle(handle), command(command), field(field), text(text), raw(raw)
    {
    }

    Stream::Stream(spore_client_t* client, std::string_view handle, std::string_view command,
                   const std::vector<std::string>& names)
        : client(client), handle(handle), command(command)
    {
        for (const auto& name : names)
            fields.emplace(name, false);
    }

    std::string_view Stream::getHandle() const
    {
        return handle;
    }

    std::string_view Stream::getCommand() const
    {
        return command;
    }

    std::string_view Stream::getField() const
    {
        return field;
    }

    std::string_view Stream::getText() const
    {
        return text;
    }

    std::string_view Stream::getRaw() const
    {
        return raw;
    }

    spore_stream_result_t Stream::chunk(spore_string_view_t name, spore_string_view_t data)
    {
        std::lock_guard<std::mutex> lk(mu);
        if (sendError != SPORE_STREAM_OK)
            return sendError;
        if (ended)
            return SPORE_STREAM_CLOSED;
        std::string_view fieldText, contents;
        if (!view(name, fieldText) || !validField(fieldText) || !view(data, contents))
            return SPORE_STREAM_INVALID_ARGUMENT;
        auto it = fields.find(std::string(fieldText));
        if (it == fields.end() || it->second)
            return SPORE_STREAM_INVALID_STATE;
        auto result = sendChunk(client, toView(handle), name, data);
        if (result == SPORE_STREAM_OK)
        {
            field = fieldText;
            text = contents;
        }
        else if (result == SPORE_STREAM_SEND_FAILED || result == SPORE_STREAM_NOT_CONNECTED)
            sendError = result;
        return result;
    }

    spore_stream_result_t Stream::finish(const char* response)
    {
        auto result = send(client, response);
        if (result == SPORE_STREAM_OK)
            ended = true;
        else
            sendError = result;
        return result;
    }

    spore_stream_result_t Stream::close(spore_string_view_t name)
    {
        std::lock_guard<std::mutex> lk(mu);
        if (sendError != SPORE_STREAM_OK)
            return sendError;
        if (ended)
            return SPORE_STREAM_CLOSED;
        std::string_view fieldText;
        if (!view(name, fieldText) || !validField(fieldText))
            return SPORE_STREAM_INVALID_ARGUMENT;
        auto it = fields.find(std::string(fieldText));
        if (it == fields.end() || it->second)
            return SPORE_STREAM_INVALID_STATE;
        auto result = sendClose(client, toView(handle), name);
        if (result == SPORE_STREAM_OK)
            it->second = true;
        else
            sendError = result;
        return result;
    }

    spore_stream_result_t Stream::complete()
    {
        std::lock_guard<std::mutex> lk(mu);
        if (sendError != SPORE_STREAM_OK)
            return sendError;
        if (ended)
            return SPORE_STREAM_CLOSED;
        for (const auto& entry : fields)
            if (!entry.second)
                return SPORE_STREAM_INVALID_STATE;
        Response response;
        response.setHandle(handle);
        response.setCommand(command);
        response.serialize();
        return finish(response.getSerialized());
    }

    spore_stream_result_t Stream::fail(spore_string_view_t code, spore_string_view_t what)
    {
        std::lock_guard<std::mutex> lk(mu);
        if (sendError != SPORE_STREAM_OK)
            return sendError;
        if (ended)
            return SPORE_STREAM_CLOSED;
        std::string_view codeText, whatText;
        if (!view(code, codeText) || !validToken(codeText) || !view(what, whatText) ||
            whatText.empty())
            return SPORE_STREAM_INVALID_ARGUMENT;
        ResponseError response;
        response.setHandle(handle);
        response.setCommand(command);
        response.setCode(codeText);
        response.setWhat(whatText);
        response.serialize();
        return finish(response.getSerialized());
    }
}

spore_stream_result_t spore_stream_open(spore_client_t* client,
                                         const spore_request_t* request,
                                         const spore_string_view_t* fields,
                                         size_t count,
                                         spore_stream_t** out)
{
    if (!out)
        return SPORE_STREAM_INVALID_ARGUMENT;
    *out = nullptr;
    if (!client || !request || !fields || count == 0)
        return SPORE_STREAM_INVALID_ARGUMENT;
    std::vector<spore_stream_option_t> options;
    options.reserve(count);
    for (size_t i = 0; i < count; ++i)
        options.push_back({SPORE_STREAM_OPTION_FIELD, fields[i], {}});
    return spore_stream_open_with_options(client, toView(request->request.getHandle()),
                                          toView(request->request.getCommand()),
                                          options.data(), options.size(), out);
}

spore_stream_result_t spore_stream_open_with_options(spore_client_t* client,
                                                     spore_string_view_t handle,
                                                     spore_string_view_t capability,
                                                     const spore_stream_option_t* options,
                                                     size_t count,
                                                     spore_stream_t** out)
{
    if (!out)
        return SPORE_STREAM_INVALID_ARGUMENT;
    *out = nullptr;
    std::string frame;
    if (!client || !options || prefix(handle, capability, frame) != SPORE_STREAM_OK)
        return SPORE_STREAM_INVALID_ARGUMENT;
    StreamOpening opening;
    if (!opening.configure(options, count))
        return SPORE_STREAM_INVALID_ARGUMENT;
    opening.appendTo(frame);
    std::unique_ptr<spore_stream_t> stream(new spore_stream_t{spore::Stream(
        client, {handle.data, handle.size}, {capability.data, capability.size}, opening.fields)});
    const auto result = send(client, frame);
    if (result != SPORE_STREAM_OK)
        return result;
    *out = stream.release();
    return SPORE_STREAM_OK;
}

spore_stream_result_t spore_stream_chunk(spore_stream_t* stream, spore_string_view_t field,
                                         spore_string_view_t text)
{
    return stream ? stream->stream.chunk(field, text) : SPORE_STREAM_INVALID_ARGUMENT;
}

spore_stream_result_t spore_stream_close(spore_stream_t* stream, spore_string_view_t field)
{
    return stream ? stream->stream.close(field) : SPORE_STREAM_INVALID_ARGUMENT;
}

spore_stream_result_t spore_stream_complete(spore_stream_t* stream)
{
    return stream ? stream->stream.complete() : SPORE_STREAM_INVALID_ARGUMENT;
}

spore_stream_result_t spore_stream_fail(spore_stream_t* stream,
                                         spore_string_view_t code,
                                         spore_string_view_t what)
{
    return stream ? stream->stream.fail(code, what) : SPORE_STREAM_INVALID_ARGUMENT;
}

void spore_stream_destroy(spore_stream_t* stream)
{
    delete stream;
}
