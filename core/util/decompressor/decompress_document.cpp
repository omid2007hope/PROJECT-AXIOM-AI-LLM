// SPDX-License-Identifier: LicenseRef-Axiom-Proprietary-2.0
/*
 * Copyright (c) 2026 Omid Teimory. All Rights Reserved.
 *
 * PROPRIETARY SOURCE-AVAILABLE SOFTWARE — NOT OPEN SOURCE.
 * Permission to view, clone, or compile this file is granted strictly on the
 * condition precedent of full compliance with the root ./LICENSE file.
 * Copying snippets, modifying, creating derivative works, redistributing,
 * commercial/SaaS use, and AI/ML training (reserved under EU Directive
 * 2019/790 Art. 4(3) and § 42h(6) Austrian UrhG) are strictly prohibited.
 * Removal or alteration of this notice violates 17 U.S.C. § 1202 and § 90d UrhG.
 */

#include "decompressor/decompress_document.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <sstream>
#include <unordered_map>
#include <vector>
#include <zlib.h>

#include "Identifier.hpp"

static bool is_valid_token(const std::string& text)
{
	if (text.empty())
	{
		return false;
	}
	size_t alphanumeric_count = 0;
	size_t alphabetic_count = 0;
	size_t non_space_count = 0;
	for (unsigned char character : text)
	{
		if (character == 0 ||
		    (character < 32 && character != '\n' && character != '\r' && character != '\t') ||
		    character == 127)
		{
			return false;
		}
		if (!std::isspace(character))
		{
			non_space_count++;
			if (std::isalnum(character))
			{
				alphanumeric_count++;
			}
			if (std::isalpha(character))
			{
				alphabetic_count++;
			}
		}
	}
	if (non_space_count == 0)
	{
		return false;
	}
	// Reject binary noise fragments like "9$k#" or "a!~"
	return (alphanumeric_count * 10 >= non_space_count * 7) &&
	       (alphabetic_count > 0 || alphanumeric_count == non_space_count);
}

static std::string inflate_stream_data(const char* compressed_data, size_t compressed_size)
{
	if (!compressed_data || compressed_size == 0)
	{
		return "";
	}

	auto run_inflate = [&](int window_bits) -> std::string
	{
		z_stream stream {};
		stream.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(compressed_data));
		stream.avail_in = static_cast<uInt>(compressed_size);

		if (inflateInit2(&stream, window_bits) != Z_OK)
		{
			return "";
		}

		std::string output;
		char chunk[16384];
		constexpr size_t max_inflated_bytes = 64 * 1024 * 1024;
		int status = Z_OK;

		while (status == Z_OK)
		{
			stream.next_out = reinterpret_cast<Bytef*>(chunk);
			stream.avail_out = sizeof(chunk);
			status = inflate(&stream, Z_NO_FLUSH);
			if (status != Z_OK && status != Z_STREAM_END && status != Z_BUF_ERROR)
			{
				inflateEnd(&stream);
				return "";
			}
			size_t produced = sizeof(chunk) - stream.avail_out;
			if (produced > 0)
			{
				if (output.size() + produced > max_inflated_bytes)
				{
					inflateEnd(&stream);
					return "";
				}
				output.append(chunk, produced);
			}
			if (status == Z_STREAM_END || (produced == 0 && stream.avail_in == 0))
			{
				break;
			}
		}

		inflateEnd(&stream);
		return output;
	};

	std::string inflated = run_inflate(MAX_WBITS);
	if (inflated.empty())
	{
		inflated = run_inflate(-MAX_WBITS);
	}
	return inflated;
}

static bool is_image_dictionary(const std::string& dictionary)
{
	return dictionary.find("/Subtype /Image") != std::string::npos ||
	       dictionary.find("/Subtype/Image") != std::string::npos ||
	       dictionary.find("/DCTDecode") != std::string::npos ||
	       dictionary.find("/JBIG2Decode") != std::string::npos ||
	       dictionary.find("/JPXDecode") != std::string::npos ||
	       dictionary.find("/CCITTFaxDecode") != std::string::npos ||
	       dictionary.find("/FontFile") != std::string::npos ||
	       dictionary.find("/Metadata") != std::string::npos;
}

// Reads one PDF literal string starting at raw[position] == '(' and leaves position just
// past the matching ')'. Handles nesting, \n \r \t \b \f, \ddd octal and line continuations.
static std::string read_pdf_literal(const std::string& raw, size_t& position, size_t limit)
{
	std::string literal;
	int depth = 1;
	++position;
	while (position < limit && depth > 0)
	{
		const char current = raw[position];
		if (current == '\\' && position + 1 < limit)
		{
			++position;
			const char escaped = raw[position];
			if (escaped >= '0' && escaped <= '7')
			{
				int code = 0;
				int digits = 0;
				while (digits < 3 && position < limit && raw[position] >= '0' &&
				       raw[position] <= '7')
				{
					code = code * 8 + (raw[position] - '0');
					++position;
					++digits;
				}
				literal += static_cast<char>(code & 0xFF);
				continue;
			}
			switch (escaped)
			{
				case 'n':
					literal += '\n';
					break;
				case 'r':
					literal += '\r';
					break;
				case 't':
					literal += '\t';
					break;
				case 'b':
					literal += '\b';
					break;
				case 'f':
					literal += '\f';
					break;
				case '\r':
					if (position + 1 < limit && raw[position + 1] == '\n')
					{
						++position;
					}
					break;
				case '\n':
					break;
				default:
					literal += escaped;
					break;
			}
		}
		else if (current == '(')
		{
			++depth;
			literal += '(';
		}
		else if (current == ')')
		{
			--depth;
			if (depth > 0)
			{
				literal += ')';
			}
		}
		else
		{
			literal += current;
		}
		++position;
	}

	// Map Windows-1252 punctuation & UTF-8 ligatures to ASCII and drop raw binary bytes
	std::string normalized;
	normalized.reserve(literal.size());
	for (size_t i = 0; i < literal.size();)
	{
		unsigned char byte = static_cast<unsigned char>(literal[i]);
		// Handle UTF-8 multi-byte ligatures if present in literal
		if (byte == 0xEF && i + 2 < literal.size())
		{
			unsigned char c1 = static_cast<unsigned char>(literal[i + 1]);
			unsigned char c2 = static_cast<unsigned char>(literal[i + 2]);
			if (c1 == 0xAC)
			{
				if (c2 == 0x80)
				{
					normalized += "ff";
					i += 3;
					continue;
				}
				if (c2 == 0x81)
				{
					normalized += "fi";
					i += 3;
					continue;
				}
				if (c2 == 0x82)
				{
					normalized += "fl";
					i += 3;
					continue;
				}
				if (c2 == 0x83)
				{
					normalized += "ffi";
					i += 3;
					continue;
				}
				if (c2 == 0x84)
				{
					normalized += "ffl";
					i += 3;
					continue;
				}
				if (c2 == 0x85)
				{
					normalized += "ft";
					i += 3;
					continue;
				}
				if (c2 == 0x86)
				{
					normalized += "st";
					i += 3;
					continue;
				}
			}
		}
		if (byte == 0xE2 && i + 2 < literal.size())
		{
			unsigned char c1 = static_cast<unsigned char>(literal[i + 1]);
			unsigned char c2 = static_cast<unsigned char>(literal[i + 2]);
			if (c1 == 0x80)
			{
				if (c2 >= 0x98 && c2 <= 0x9B)
				{
					normalized += '\'';
					i += 3;
					continue;
				}
				if (c2 >= 0x9C && c2 <= 0x9F)
				{
					normalized += '"';
					i += 3;
					continue;
				}
				if (c2 >= 0x90 && c2 <= 0x95)
				{
					normalized += '-';
					i += 3;
					continue;
				}
				if (c2 == 0xA6)
				{
					normalized += "...";
					i += 3;
					continue;
				}
			}
		}
		if (byte < 128)
		{
			normalized += static_cast<char>(byte);
			++i;
		}
		else if (byte == 0x91 || byte == 0x92)
		{
			normalized += '\'';
			++i;
		}
		else if (byte == 0x93 || byte == 0x94)
		{
			normalized += '"';
			++i;
		}
		else if (byte == 0x96 || byte == 0x97 || byte == 0xAD)
		{
			normalized += '-';
			++i;
		}
		else if (byte == 0x95)
		{
			normalized += '*';
			++i;
		}
		else if (byte == 0x85)
		{
			normalized += "...";
			++i;
		}
		else if (byte == 0xA0)
		{
			normalized += ' ';
			++i;
		}
		else
		{
			++i; // drop unknown binary byte
		}
	}
	return normalized;
}

static void append_unicode_codepoint(std::string& out, uint32_t code)
{
	if (code == 0xFB00)
	{
		out += "ff";
		return;
	}
	if (code == 0xFB01)
	{
		out += "fi";
		return;
	}
	if (code == 0xFB02)
	{
		out += "fl";
		return;
	}
	if (code == 0xFB03)
	{
		out += "ffi";
		return;
	}
	if (code == 0xFB04)
	{
		out += "ffl";
		return;
	}
	if (code >= 0x2018 && code <= 0x201B)
	{
		out += '\'';
		return;
	}
	if (code >= 0x201C && code <= 0x201F)
	{
		out += '"';
		return;
	}
	if (code >= 0x2010 && code <= 0x2015)
	{
		out += '-';
		return;
	}
	if (code == 0x00A0)
	{
		out += ' ';
		return;
	}
	if (code < 0x80)
	{
		if (code >= 32 || code == '\n' || code == '\r' || code == '\t')
		{
			out += static_cast<char>(code);
		}
	}
	else if (code < 0x800)
	{
		out += static_cast<char>(0xC0 | (code >> 6));
		out += static_cast<char>(0x80 | (code & 0x3F));
	}
	else if (code < 0x10000)
	{
		out += static_cast<char>(0xE0 | (code >> 12));
		out += static_cast<char>(0x80 | ((code >> 6) & 0x3F));
		out += static_cast<char>(0x80 | (code & 0x3F));
	}
	else if (code <= 0x10FFFF)
	{
		out += static_cast<char>(0xF0 | (code >> 18));
		out += static_cast<char>(0x80 | ((code >> 12) & 0x3F));
		out += static_cast<char>(0x80 | ((code >> 6) & 0x3F));
		out += static_cast<char>(0x80 | (code & 0x3F));
	}
}

static int parse_hex_nibble(char c)
{
	if (c >= '0' && c <= '9')
		return c - '0';
	if (c >= 'a' && c <= 'f')
		return 10 + (c - 'a');
	if (c >= 'A' && c <= 'F')
		return 10 + (c - 'A');
	return -1;
}

static std::string parse_hex_token(const std::string& raw,
                                   size_t& position,
                                   size_t limit,
                                   std::vector<uint8_t>* raw_bytes = nullptr)
{
	std::vector<uint8_t> bytes;
	++position; // skip '<'
	int high_nibble = -1;
	while (position < limit && raw[position] != '>')
	{
		int nib = parse_hex_nibble(raw[position]);
		if (nib >= 0)
		{
			if (high_nibble < 0)
			{
				high_nibble = nib;
			}
			else
			{
				bytes.push_back(static_cast<uint8_t>((high_nibble << 4) | nib));
				high_nibble = -1;
			}
		}
		++position;
	}
	if (high_nibble >= 0)
	{
		bytes.push_back(static_cast<uint8_t>(high_nibble << 4));
	}
	if (position < limit && raw[position] == '>')
	{
		++position;
	}
	if (raw_bytes)
	{
		*raw_bytes = bytes;
	}
	std::string decoded;
	if (bytes.size() >= 2 && bytes[0] == 0xFE && bytes[1] == 0xFF)
	{
		for (size_t i = 2; i + 1 < bytes.size(); i += 2)
		{
			uint32_t cp = (static_cast<uint32_t>(bytes[i]) << 8) | bytes[i + 1];
			append_unicode_codepoint(decoded, cp);
		}
	}
	else
	{
		for (uint8_t b : bytes)
		{
			if (b >= 32 && b < 127)
			{
				decoded += static_cast<char>(b);
			}
		}
	}
	return decoded;
}

static void parse_tounicode_cmap(const std::string& stream_data,
                                 std::unordered_map<uint16_t, std::string>& cmap,
                                 bool& two_byte_codes)
{
	const size_t len = stream_data.size();
	size_t pos = 0;
	while (pos < len)
	{
		size_t bfchar = stream_data.find("beginbfchar", pos);
		size_t bfrange = stream_data.find("beginbfrange", pos);
		if (bfchar == std::string::npos && bfrange == std::string::npos)
		{
			break;
		}
		if (bfchar != std::string::npos && (bfrange == std::string::npos || bfchar < bfrange))
		{
			size_t end_sec = stream_data.find("endbfchar", bfchar + 11);
			if (end_sec == std::string::npos)
				break;
			size_t cur = bfchar + 11;
			while (cur < end_sec)
			{
				size_t s1 = stream_data.find('<', cur);
				if (s1 == std::string::npos || s1 >= end_sec)
					break;
				std::vector<uint8_t> src_bytes;
				parse_hex_token(stream_data, s1, end_sec, &src_bytes);
				size_t s2 = stream_data.find('<', s1);
				if (s2 == std::string::npos || s2 >= end_sec)
					break;
				std::vector<uint8_t> dst_bytes;
				parse_hex_token(stream_data, s2, end_sec, &dst_bytes);
				cur = s2;
				if (!src_bytes.empty() && !dst_bytes.empty())
				{
					if (src_bytes.size() == 2)
						two_byte_codes = true;
					uint16_t code =
					    (src_bytes.size() >= 2)
					        ? ((static_cast<uint16_t>(src_bytes[0]) << 8) | src_bytes[1])
					        : src_bytes[0];
					std::string utf8;
					if (dst_bytes.size() >= 2 && (dst_bytes.size() % 2 == 0))
					{
						for (size_t k = 0; k + 1 < dst_bytes.size(); k += 2)
						{
							uint32_t cp =
							    (static_cast<uint32_t>(dst_bytes[k]) << 8) | dst_bytes[k + 1];
							append_unicode_codepoint(utf8, cp);
						}
					}
					else
					{
						for (uint8_t b : dst_bytes)
							append_unicode_codepoint(utf8, b);
					}
					if (!utf8.empty())
						cmap[code] = std::move(utf8);
				}
			}
			pos = end_sec + 9;
		}
		else
		{
			size_t end_sec = stream_data.find("endbfrange", bfrange + 12);
			if (end_sec == std::string::npos)
				break;
			size_t cur = bfrange + 12;
			while (cur < end_sec)
			{
				size_t s1 = stream_data.find('<', cur);
				if (s1 == std::string::npos || s1 >= end_sec)
					break;
				std::vector<uint8_t> lo_bytes;
				parse_hex_token(stream_data, s1, end_sec, &lo_bytes);
				size_t s2 = stream_data.find('<', s1);
				if (s2 == std::string::npos || s2 >= end_sec)
					break;
				std::vector<uint8_t> hi_bytes;
				parse_hex_token(stream_data, s2, end_sec, &hi_bytes);
				while (s2 < end_sec && std::isspace(static_cast<unsigned char>(stream_data[s2])))
					++s2;
				if (s2 >= end_sec)
					break;
				if (stream_data[s2] == '<')
				{
					std::vector<uint8_t> dst_bytes;
					parse_hex_token(stream_data, s2, end_sec, &dst_bytes);
					cur = s2;
					if (!lo_bytes.empty() && !hi_bytes.empty() && !dst_bytes.empty())
					{
						if (lo_bytes.size() == 2)
							two_byte_codes = true;
						uint16_t lo =
						    (lo_bytes.size() >= 2)
						        ? ((static_cast<uint16_t>(lo_bytes[0]) << 8) | lo_bytes[1])
						        : lo_bytes[0];
						uint16_t hi =
						    (hi_bytes.size() >= 2)
						        ? ((static_cast<uint16_t>(hi_bytes[0]) << 8) | hi_bytes[1])
						        : hi_bytes[0];
						uint32_t base_cp =
						    (dst_bytes.size() >= 2)
						        ? ((static_cast<uint32_t>(dst_bytes[0]) << 8) | dst_bytes[1])
						        : dst_bytes[0];
						for (uint32_t c = lo; c <= hi && (c - lo) <= 1024; ++c)
						{
							std::string utf8;
							append_unicode_codepoint(utf8, base_cp + (c - lo));
							if (!utf8.empty())
								cmap[static_cast<uint16_t>(c)] = std::move(utf8);
						}
					}
				}
				else if (stream_data[s2] == '[')
				{
					size_t close_br = stream_data.find(']', s2);
					cur = (close_br == std::string::npos) ? end_sec : (close_br + 1);
				}
				else
				{
					cur = s2 + 1;
				}
			}
			pos = end_sec + 10;
		}
	}
}

static std::string decode_pdf_hex(const std::string& raw,
                                  size_t& position,
                                  size_t limit,
                                  const std::unordered_map<uint16_t, std::string>& cmap,
                                  bool two_byte_codes)
{
	std::vector<uint8_t> bytes;
	std::string fallback = parse_hex_token(raw, position, limit, &bytes);
	if (cmap.empty() || bytes.empty())
	{
		return fallback;
	}
	std::string mapped;
	if (two_byte_codes && bytes.size() % 2 == 0)
	{
		for (size_t i = 0; i + 1 < bytes.size(); i += 2)
		{
			uint16_t code = (static_cast<uint16_t>(bytes[i]) << 8) | bytes[i + 1];
			auto it = cmap.find(code);
			if (it != cmap.end())
				mapped += it->second;
		}
	}
	else
	{
		for (uint8_t b : bytes)
		{
			auto it = cmap.find(static_cast<uint16_t>(b));
			if (it != cmap.end())
				mapped += it->second;
			else if (b >= 32 && b < 127)
				mapped += static_cast<char>(b);
		}
	}
	return mapped.empty() ? fallback : mapped;
}

static void extract_text_runs(const std::string& raw,
                              std::ostringstream& extracted,
                              const std::unordered_map<uint16_t, std::string>& cmap = {},
                              bool two_byte_codes = false)
{
	const size_t length = raw.size();
	size_t position = 0;

	while (position < length)
	{
		size_t begin_text = raw.find("BT", position);
		if (begin_text == std::string::npos)
		{
			break;
		}

		bool valid_before =
		    (begin_text == 0 || std::isspace(static_cast<unsigned char>(raw[begin_text - 1])));
		bool valid_after = (begin_text + 2 < length &&
		                    std::isspace(static_cast<unsigned char>(raw[begin_text + 2])));
		if (!valid_before || !valid_after)
		{
			position = begin_text + 2;
			continue;
		}

		size_t end_text = begin_text + 2;
		bool found_end = false;
		while (end_text < length)
		{
			end_text = raw.find("ET", end_text);
			if (end_text == std::string::npos || (end_text - begin_text) > 65536)
			{
				break;
			}
			bool end_valid_before = std::isspace(static_cast<unsigned char>(raw[end_text - 1])) ||
			                        raw[end_text - 1] == ')' || raw[end_text - 1] == ']' ||
			                        raw[end_text - 1] == '>';
			bool end_valid_after = (end_text + 2 == length ||
			                        std::isspace(static_cast<unsigned char>(raw[end_text + 2])));
			if (end_valid_before && end_valid_after)
			{
				found_end = true;
				break;
			}
			end_text += 2;
		}

		if (!found_end)
		{
			position = begin_text + 2;
			continue;
		}

		bool is_binary_chunk = false;
		for (size_t index = begin_text; index < end_text; ++index)
		{
			unsigned char character = static_cast<unsigned char>(raw[index]);
			if (character == 0 ||
			    (character < 32 && character != '\n' && character != '\r' && character != '\t'))
			{
				is_binary_chunk = true;
				break;
			}
		}
		if (is_binary_chunk)
		{
			position = begin_text + 2;
			continue;
		}

		size_t scan_index = begin_text + 2;
		while (scan_index < end_text)
		{
			if (raw[scan_index] == '(')
			{
				std::string literal = read_pdf_literal(raw, scan_index, end_text);
				if (is_valid_token(literal))
				{
					extracted << literal << " ";
				}
			}
			else if (raw[scan_index] == '<' &&
			         (scan_index + 1 >= end_text || raw[scan_index + 1] != '<'))
			{
				std::string hex_str =
				    decode_pdf_hex(raw, scan_index, end_text, cmap, two_byte_codes);
				if (is_valid_token(hex_str))
				{
					extracted << hex_str << " ";
				}
			}
			else if (raw[scan_index] == '[')
			{
				// TJ array: literals and hex runs of one word; only a large negative
				// kerning value (below -200) is a real word gap
				std::string joined;
				++scan_index;
				while (scan_index < end_text && raw[scan_index] != ']')
				{
					if (raw[scan_index] == '(')
					{
						joined += read_pdf_literal(raw, scan_index, end_text);
					}
					else if (raw[scan_index] == '<' &&
					         (scan_index + 1 >= end_text || raw[scan_index + 1] != '<'))
					{
						joined += decode_pdf_hex(raw, scan_index, end_text, cmap, two_byte_codes);
					}
					else if (raw[scan_index] == '-' || raw[scan_index] == '+' ||
					         raw[scan_index] == '.' ||
					         std::isdigit(static_cast<unsigned char>(raw[scan_index])))
					{
						char* number_end = nullptr;
						const double kerning = std::strtod(raw.c_str() + scan_index, &number_end);
						const size_t consumed =
						    static_cast<size_t>(number_end - (raw.c_str() + scan_index));
						if (consumed == 0)
						{
							++scan_index;
						}
						else
						{
							scan_index += consumed;
							if (kerning < -200.0)
							{
								joined += ' ';
							}
						}
					}
					else
					{
						++scan_index;
					}
				}
				if (is_valid_token(joined))
				{
					extracted << joined << " ";
				}
			}
			else
			{
				scan_index++;
			}
		}
		position = end_text + 2;
	}
}

// Subset fonts with custom encodings turn real text into shifted glyph codes that still look
// like words ("obk^jfkd"). Natural Latin-script text puts about 70% of its letters in
// {e,t,a,o,i,n,s,h,r}; a stream of at least 60 letters below 50% is a mis-encoded stream.
static bool has_natural_letters(const std::string& text)
{
	size_t letter_count = 0;
	size_t common_count = 0;
	for (unsigned char character : text)
	{
		if (!std::isalpha(character))
		{
			continue;
		}
		++letter_count;
		switch (std::tolower(character))
		{
			case 'e':
			case 't':
			case 'a':
			case 'o':
			case 'i':
			case 'n':
			case 's':
			case 'h':
			case 'r':
				++common_count;
				break;
			default:
				break;
		}
	}
	return letter_count < 60 || common_count * 100 >= letter_count * 50;
}

// Extracts the text of one PDF content stream, dropping it whole if it is mis-encoded
static void extract_pdf_text(const std::string& raw,
                             std::ostringstream& extracted,
                             const std::unordered_map<uint16_t, std::string>& cmap = {},
                             bool two_byte_codes = false)
{
	std::ostringstream stream_text;
	extract_text_runs(raw, stream_text, cmap, two_byte_codes);
	const std::string text = stream_text.str();
	if (has_natural_letters(text))
	{
		extracted << text;
	}
}

static size_t parse_direct_stream_length(const std::string& dictionary)
{
	size_t pos = dictionary.rfind("/Length");
	if (pos == std::string::npos)
	{
		return 0;
	}
	pos += 7;
	while (pos < dictionary.size() && std::isspace(static_cast<unsigned char>(dictionary[pos])))
	{
		++pos;
	}
	if (pos >= dictionary.size() || !std::isdigit(static_cast<unsigned char>(dictionary[pos])))
	{
		return 0;
	}
	char* end_num = nullptr;
	unsigned long long first_num = std::strtoull(dictionary.c_str() + pos, &end_num, 10);
	size_t after_first = static_cast<size_t>(end_num - dictionary.c_str());
	size_t lookahead = after_first;
	while (lookahead < dictionary.size() &&
	       std::isspace(static_cast<unsigned char>(dictionary[lookahead])))
	{
		++lookahead;
	}
	// Check if "/Length X Y R" indirect object reference
	if (lookahead < dictionary.size() &&
	    std::isdigit(static_cast<unsigned char>(dictionary[lookahead])))
	{
		char* end_gen = nullptr;
		(void)std::strtoull(dictionary.c_str() + lookahead, &end_gen, 10);
		size_t after_gen = static_cast<size_t>(end_gen - dictionary.c_str());
		while (after_gen < dictionary.size() &&
		       std::isspace(static_cast<unsigned char>(dictionary[after_gen])))
		{
			++after_gen;
		}
		if (after_gen < dictionary.size() && dictionary[after_gen] == 'R')
		{
			return 0;
		}
	}
	return static_cast<size_t>(first_num);
}

// True when the bytes are plausible text: no NUL and at most 1% control characters
static bool looks_like_text(const std::string& content)
{
	size_t control_bytes = 0;
	for (unsigned char character : content)
	{
		if (character == 0)
		{
			return false;
		}
		if ((character < 32 && character != '\t' && character != '\n' && character != '\r' &&
		     character != '\f') ||
		    character == 127)
		{
			++control_bytes;
		}
	}
	return control_bytes * 100 <= content.size();
}

std::string DecompressDocument::decompress_text(const std::filesystem::path& file_path)
{
	std::ifstream in(file_path, std::ios::binary);
	if (!in)
	{
		return "";
	}

	std::ostringstream ss;
	ss << in.rdbuf();
	std::string content = ss.str();

	// Binary data renamed to a text extension must never reach the text tokenizer
	if (!looks_like_text(content))
	{
		return "";
	}

	// Strip UTF-8 BOM if present
	if (content.size() >= 3 && static_cast<unsigned char>(content[0]) == 0xEF &&
	    static_cast<unsigned char>(content[1]) == 0xBB &&
	    static_cast<unsigned char>(content[2]) == 0xBF)
	{
		content.erase(0, 3);
	}

	// Normalize Windows CRLF and legacy CR line endings to canonical LF
	if (content.find('\r') != std::string::npos)
	{
		std::string normalized;
		normalized.reserve(content.size());
		for (size_t index = 0; index < content.size(); ++index)
		{
			if (content[index] == '\r')
			{
				if (index + 1 < content.size() && content[index + 1] == '\n')
				{
					++index;
				}
				normalized.push_back('\n');
			}
			else
			{
				normalized.push_back(content[index]);
			}
		}
		content.swap(normalized);
	}

	return content;
}

std::string DecompressDocument::decompress_markdown(const std::filesystem::path& file_path)
{
	return decompress_text(file_path);
}

std::string DecompressDocument::decompress_pdf(const std::filesystem::path& file_path)
{
	std::ifstream in(file_path, std::ios::binary);
	if (!in)
	{
		return "";
	}

	std::string raw((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
	if (raw.empty())
	{
		return "";
	}

	std::ostringstream extracted;
	const size_t length = raw.size();
	std::unordered_map<uint16_t, std::string> unicode_cmap;
	bool two_byte_codes = false;
	std::vector<std::string> content_streams;
	size_t cursor = 0;

	while (cursor < length)
	{
		size_t stream_position = raw.find("stream", cursor);
		if (stream_position == std::string::npos)
		{
			content_streams.push_back(raw.substr(cursor));
			break;
		}

		// Verify "stream" is a standalone PDF keyword followed by EOL
		bool valid_keyword_before =
		    (stream_position == 0 ||
		     std::isspace(static_cast<unsigned char>(raw[stream_position - 1])) ||
		     raw[stream_position - 1] == '>');
		size_t data_start = stream_position + 6;
		bool valid_keyword_after = false;
		if (data_start < length)
		{
			if (raw[data_start] == '\r' && data_start + 1 < length && raw[data_start + 1] == '\n')
			{
				data_start += 2;
				valid_keyword_after = true;
			}
			else if (raw[data_start] == '\n' || raw[data_start] == '\r')
			{
				data_start += 1;
				valid_keyword_after = true;
			}
		}

		if (!valid_keyword_before || !valid_keyword_after)
		{
			if (stream_position + 6 > cursor)
			{
				content_streams.push_back(raw.substr(cursor, stream_position + 6 - cursor));
			}
			cursor = stream_position + 6;
			continue;
		}

		if (stream_position > cursor)
		{
			content_streams.push_back(raw.substr(cursor, stream_position - cursor));
		}

		size_t dictionary_lookback = (stream_position > 1024) ? (stream_position - 1024) : 0;
		size_t object_position = raw.rfind("obj", stream_position);
		if (object_position != std::string::npos && object_position > dictionary_lookback)
		{
			dictionary_lookback = object_position;
		}
		std::string dictionary =
		    raw.substr(dictionary_lookback, stream_position - dictionary_lookback);

		const size_t declared_length = parse_direct_stream_length(dictionary);
		size_t endstream_position = std::string::npos;
		bool length_verified = false;
		if (declared_length > 0 && data_start + declared_length <= length)
		{
			size_t probe = data_start + declared_length;
			while (probe < length &&
			       (raw[probe] == '\r' || raw[probe] == '\n' || raw[probe] == ' '))
			{
				++probe;
			}
			if (probe + 9 <= length && raw.compare(probe, 9, "endstream") == 0)
			{
				endstream_position = probe;
				length_verified = true;
			}
		}
		if (endstream_position == std::string::npos)
		{
			endstream_position = raw.find("endstream", data_start);
		}
		if (endstream_position == std::string::npos)
		{
			break;
		}

		if (!is_image_dictionary(dictionary))
		{
			size_t data_end = length_verified ? (data_start + declared_length) : endstream_position;
			if (!length_verified)
			{
				if (data_end > data_start && raw[data_end - 1] == '\n')
				{
					data_end--;
				}
				if (data_end > data_start && raw[data_end - 1] == '\r')
				{
					data_end--;
				}
			}

			std::string decoded_payload;
			if (dictionary.find("/FlateDecode") != std::string::npos)
			{
				if (data_end > data_start)
				{
					decoded_payload =
					    inflate_stream_data(raw.data() + data_start, data_end - data_start);
				}
			}
			else if (dictionary.find("/Filter") == std::string::npos)
			{
				if (data_end > data_start)
				{
					decoded_payload = raw.substr(data_start, data_end - data_start);
				}
			}
			if (!decoded_payload.empty())
			{
				if (decoded_payload.find("beginbfchar") != std::string::npos ||
				    decoded_payload.find("beginbfrange") != std::string::npos)
				{
					parse_tounicode_cmap(decoded_payload, unicode_cmap, two_byte_codes);
				}
				else
				{
					content_streams.push_back(std::move(decoded_payload));
				}
			}
		}

		cursor = endstream_position + 9;
	}

	for (const std::string& stream_body : content_streams)
	{
		extract_pdf_text(stream_body, extracted, unicode_cmap, two_byte_codes);
	}

	return extracted.str();
}

static std::string decode_xml_entities(const std::string& input)
{
	std::string out;
	out.reserve(input.size());
	for (size_t i = 0; i < input.size(); ++i)
	{
		if (input[i] == '&')
		{
			size_t semi = input.find(';', i + 1);
			if (semi != std::string::npos && semi - i <= 12)
			{
				std::string ent = input.substr(i + 1, semi - i - 1);
				if (ent == "amp")
				{
					out += '&';
					i = semi;
					continue;
				}
				if (ent == "lt")
				{
					out += '<';
					i = semi;
					continue;
				}
				if (ent == "gt")
				{
					out += '>';
					i = semi;
					continue;
				}
				if (ent == "quot")
				{
					out += '"';
					i = semi;
					continue;
				}
				if (ent == "apos")
				{
					out += '\'';
					i = semi;
					continue;
				}
				if (ent == "nbsp")
				{
					out += ' ';
					i = semi;
					continue;
				}
				if (!ent.empty() && ent[0] == '#')
				{
					uint32_t cp = 0;
					if (ent.size() > 1 && (ent[1] == 'x' || ent[1] == 'X'))
					{
						cp = static_cast<uint32_t>(std::strtoul(ent.c_str() + 2, nullptr, 16));
					}
					else
					{
						cp = static_cast<uint32_t>(std::strtoul(ent.c_str() + 1, nullptr, 10));
					}
					if (cp > 0)
					{
						append_unicode_codepoint(out, cp);
						i = semi;
						continue;
					}
				}
			}
		}
		out += input[i];
	}
	return out;
}

static void extract_docx_xml(const std::string& xml, std::ostringstream& extracted)
{
	const size_t length = xml.size();
	for (size_t index = 0; index < length; ++index)
	{
		if (xml[index] != '<')
		{
			continue;
		}
		if (index + 5 < length && xml.compare(index, 5, "</w:p") == 0 &&
		    (xml[index + 5] == '>' || xml[index + 5] == ' '))
		{
			extracted << "\n";
		}
		else if (index + 6 < length && xml.compare(index, 6, "</w:tc") == 0 &&
		         (xml[index + 6] == '>' || xml[index + 6] == ' '))
		{
			extracted << " ";
		}
		else if (index + 6 < length && xml.compare(index, 6, "<w:tab") == 0 &&
		         (xml[index + 6] == '/' || xml[index + 6] == '>' || xml[index + 6] == ' '))
		{
			extracted << "\t";
		}
		else if (index + 5 < length &&
		         (xml.compare(index, 5, "<w:br") == 0 || xml.compare(index, 5, "<w:cr") == 0) &&
		         (xml[index + 5] == '/' || xml[index + 5] == '>' || xml[index + 5] == ' '))
		{
			extracted << "\n";
		}
		else if (index + 4 < length && xml.compare(index, 4, "<w:t") == 0 &&
		         (xml[index + 4] == '>' || xml[index + 4] == ' '))
		{
			size_t tag_close = xml.find('>', index + 4);
			if (tag_close != std::string::npos && (tag_close == 0 || xml[tag_close - 1] != '/'))
			{
				size_t content_start = tag_close + 1;
				size_t end_tag = xml.find("</w:t>", content_start);
				if (end_tag != std::string::npos)
				{
					if (end_tag > content_start)
					{
						extracted << decode_xml_entities(
						    xml.substr(content_start, end_tag - content_start));
					}
					index = end_tag + 5;
				}
			}
		}
	}
}

static uint16_t read_zip_u16(const unsigned char* p)
{
	uint16_t v = 0;
	std::memcpy(&v, p, sizeof(uint16_t));
	return v;
}

static uint32_t read_zip_u32(const unsigned char* p)
{
	uint32_t v = 0;
	std::memcpy(&v, p, sizeof(uint32_t));
	return v;
}

std::string DecompressDocument::decompress_docx(const std::filesystem::path& file_path)
{
	std::ifstream in(file_path, std::ios::binary);
	if (!in)
	{
		return "";
	}

	std::string raw((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
	if (raw.empty())
	{
		return "";
	}

	std::ostringstream extracted;
	const size_t length = raw.size();
	bool parsed_central_directory = false;

	// 1. Parse ZIP End-of-Central-Directory (PK\x05\x06) + Central Directory (PK\x01\x02)
	if (length >= 22)
	{
		const size_t min_eocd = (length > 65557) ? (length - 65557) : 0;
		size_t eocd_pos = std::string::npos;
		for (size_t pos = length - 22;; --pos)
		{
			if (raw[pos] == 'P' && raw[pos + 1] == 'K' && raw[pos + 2] == '\x05' &&
			    raw[pos + 3] == '\x06')
			{
				eocd_pos = pos;
				break;
			}
			if (pos == min_eocd)
			{
				break;
			}
		}

		if (eocd_pos != std::string::npos)
		{
			const auto* eocd = reinterpret_cast<const unsigned char*>(raw.data() + eocd_pos);
			const uint16_t cd_entries = read_zip_u16(eocd + 10);
			const uint32_t cd_size = read_zip_u32(eocd + 12);
			const uint32_t cd_offset = read_zip_u32(eocd + 16);
			if (static_cast<size_t>(cd_offset) + cd_size <= eocd_pos)
			{
				parsed_central_directory = true;
				size_t cd_pos = cd_offset;
				for (uint16_t entry = 0; entry < cd_entries && cd_pos + 46 <= cd_offset + cd_size;
				     ++entry)
				{
					const auto* cd = reinterpret_cast<const unsigned char*>(raw.data() + cd_pos);
					if (cd[0] != 'P' || cd[1] != 'K' || cd[2] != '\x01' || cd[3] != '\x02')
					{
						break;
					}
					const uint16_t method = read_zip_u16(cd + 10);
					const uint32_t comp_size = read_zip_u32(cd + 20);
					const uint16_t name_len = read_zip_u16(cd + 28);
					const uint16_t extra_len = read_zip_u16(cd + 30);
					const uint16_t comment_len = read_zip_u16(cd + 32);
					const uint32_t local_offset = read_zip_u32(cd + 42);
					if (cd_pos + 46 + name_len > length)
					{
						break;
					}
					std::string entry_name = raw.substr(cd_pos + 46, name_len);
					cd_pos += 46 + name_len + extra_len + comment_len;

					if (entry_name == "word/document.xml" &&
					    static_cast<size_t>(local_offset) + 30 <= length)
					{
						const auto* lfh =
						    reinterpret_cast<const unsigned char*>(raw.data() + local_offset);
						if (lfh[0] == 'P' && lfh[1] == 'K' && lfh[2] == '\x03' && lfh[3] == '\x04')
						{
							const uint16_t lfh_name = read_zip_u16(lfh + 26);
							const uint16_t lfh_extra = read_zip_u16(lfh + 28);
							const size_t data_offset =
							    static_cast<size_t>(local_offset) + 30 + lfh_name + lfh_extra;
							if (comp_size > 0 && data_offset + comp_size <= length)
							{
								if (method == 8)
								{
									std::string xml =
									    inflate_stream_data(raw.data() + data_offset, comp_size);
									if (!xml.empty())
									{
										extract_docx_xml(xml, extracted);
									}
								}
								else if (method == 0)
								{
									extract_docx_xml(raw.substr(data_offset, comp_size), extracted);
								}
							}
						}
					}
				}
			}
		}
	}

	// 2. Fallback local-header scan when no EOCD exists
	if (!parsed_central_directory)
	{
		size_t position = 0;
		while (position + 30 <= length)
		{
			size_t signature = raw.find("PK\x03\x04", position);
			if (signature == std::string::npos || signature + 30 > length)
			{
				break;
			}
			const auto* header = reinterpret_cast<const unsigned char*>(raw.data() + signature);
			uint16_t method = read_zip_u16(header + 8);
			uint32_t compressed_size = read_zip_u32(header + 18);
			uint16_t name_length = read_zip_u16(header + 26);
			uint16_t extra_length = read_zip_u16(header + 28);

			size_t data_offset = signature + 30 + name_length + extra_length;
			if (name_length == 0 || name_length > 512 || data_offset > length)
			{
				position = signature + 4;
				continue;
			}

			std::string entry_name = raw.substr(signature + 30, name_length);
			size_t payload_length = compressed_size;
			if (payload_length == 0 || data_offset + payload_length > length)
			{
				size_t next_lfh = raw.find("PK\x03\x04", data_offset);
				size_t next_cd = raw.find("PK\x01\x02", data_offset);
				size_t boundary = std::min(next_lfh, next_cd);
				payload_length = (boundary != std::string::npos) ? (boundary - data_offset)
				                                                 : (length - data_offset);
			}

			if (entry_name.find("word/") != std::string::npos &&
			    entry_name.find(".xml") != std::string::npos && payload_length > 0)
			{
				if (method == 8)
				{
					std::string xml = inflate_stream_data(raw.data() + data_offset, payload_length);
					if (!xml.empty())
					{
						extract_docx_xml(xml, extracted);
					}
				}
				else if (method == 0)
				{
					extract_docx_xml(raw.substr(data_offset, payload_length), extracted);
				}
			}

			position = (compressed_size > 0 && data_offset + compressed_size <= length)
			               ? (data_offset + compressed_size)
			               : (data_offset + 1);
		}
	}

	// 3. Fallback for uncompressed/synthetic XML buffers containing <w:t>
	if (extracted.str().empty() && raw.find("<w:t") != std::string::npos)
	{
		extract_docx_xml(raw, extracted);
	}

	return extracted.str();
}

std::string DecompressDocument::extract_text(const std::filesystem::path& file_path)
{
	IdentifiedFile info = Identifier::identify(file_path);
	switch (info.format)
	{
		case FileFormat::PDF:
			return decompress_pdf(file_path);
		case FileFormat::DOCX:
			return decompress_docx(file_path);
		case FileFormat::MD:
			return decompress_markdown(file_path);
		case FileFormat::TXT:
		case FileFormat::JSON:
		case FileFormat::CSV:
		case FileFormat::LOG:
		case FileFormat::CODE:
			return decompress_text(file_path);
		default:
			return "";
	}
}
