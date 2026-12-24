#include "5-collections/http/impl/reason_of.hpp"


[[nodiscard]] auto ca::http::impl::reason_of(const ca::u32 status) noexcept -> ca::sv::str {
	switch (status) {
	case 200U: return "OK";
	case 201U: return "Created";
	case 202U: return "Accepted";
	case 203U: return "Non-Authoritative Information";
	case 204U: return "No Content";
	case 205U: return "Reset Content";
	case 206U: return "Partial Content";
	case 300U: return "Multiple Choices";
	case 301U: return "Moved Permanently";
	case 302U: return "Found";
	case 303U: return "See Other";
	case 304U: return "Not Modified";
	case 307U: return "Temporary Redirect";
	case 308U: return "Permanent Redirect";
	case 400U: return "Bad Request";
	case 401U: return "Unauthorized";
	case 402U: return "Payment Required";
	case 403U: return "Forbidden";
	case 404U: return "Not Found";
	case 405U: return "Method Not Allowed";
	case 406U: return "Not Acceptable";
	case 407U: return "Proxy Authentication Required";
	case 408U: return "Request Timeout";
	case 409U: return "Conflict";
	case 410U: return "Gone";
	case 411U: return "Length Required";
	case 412U: return "Precondition Failed";
	case 413U: return "Content Too Large";
	case 414U: return "URI Too Long";
	case 415U: return "Unsupported Media Type";
	case 416U: return "Range Not Satisfiable";
	case 417U: return "Expectation Failed";
	case 421U: return "Misdirected Request";
	case 422U: return "Unprocessable Content";
	case 426U: return "Upgrade Required";
	case 428U: return "Precondition Required";
	case 429U: return "Too Many Requests";
	case 431U: return "Request Header Fields Too Large";
	case 500U: return "Internal Server Error";
	case 501U: return "Not Implemented";
	case 502U: return "Bad Gateway";
	case 503U: return "Service Unavailable";
	case 504U: return "Gateway Timeout";
	case 505U: return "HTTP Version Not Supported";
	default: return "";
	}
}
