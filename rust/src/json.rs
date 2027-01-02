//! A small JSON reader. Mojang's version manifest and asset indexes — and the C++
//! installer's `installed.json` marker — are JSON, and std has none. Just enough for
//! those files: objects, arrays, strings with escapes, numbers (as `f64`), bools and
//! null. Depth-bounded so a corrupt file fails instead of recursing forever.

use std::fmt;

/// One parsed JSON value.
#[derive(Debug, Clone, PartialEq)]
pub enum Json {
    Null,
    Bool(bool),
    Num(f64),
    Str(String),
    Arr(Vec<Json>),
    Obj(Vec<(String, Json)>),
}

/// Why a text was not JSON.
#[derive(Debug, Clone, PartialEq, Eq)]
pub enum JsonError {
    /// The text ended mid-value.
    Truncated,
    /// A character the grammar does not allow here.
    Unexpected(char),
    /// A string (or its escape) that is not well-formed.
    BadString,
    /// A token that is not a number where a number belongs.
    BadNumber,
    /// Non-whitespace after the top-level value.
    TrailingData,
    /// Nesting deeper than any real manifest goes.
    DepthLimit,
}

impl fmt::Display for JsonError {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        match self {
            JsonError::Truncated => write!(f, "JSON ended early"),
            JsonError::Unexpected(c) => write!(f, "unexpected character {c:?} in JSON"),
            JsonError::BadString => write!(f, "bad JSON string"),
            JsonError::BadNumber => write!(f, "bad JSON number"),
            JsonError::TrailingData => write!(f, "trailing data after JSON value"),
            JsonError::DepthLimit => write!(f, "JSON nested too deeply"),
        }
    }
}

impl std::error::Error for JsonError {}

const MAX_DEPTH: usize = 128;

impl Json {
    /// An object's entry by key.
    pub fn get(&self, key: &str) -> Option<&Json> {
        match self {
            Json::Obj(entries) => entries.iter().find(|(k, _)| k == key).map(|(_, v)| v),
            _ => None,
        }
    }

    pub fn as_str(&self) -> Option<&str> {
        match self {
            Json::Str(s) => Some(s),
            _ => None,
        }
    }

    pub fn as_arr(&self) -> Option<&[Json]> {
        match self {
            Json::Arr(items) => Some(items),
            _ => None,
        }
    }
}

struct Parser {
    chars: Vec<char>,
    pos: usize,
}

impl Parser {
    fn peek(&self) -> Option<char> {
        self.chars.get(self.pos).copied()
    }

    fn next(&mut self) -> Option<char> {
        let c = self.peek()?;
        self.pos += 1;
        Some(c)
    }

    fn skip_ws(&mut self) {
        while matches!(self.peek(), Some(' ' | '\t' | '\n' | '\r')) {
            self.pos += 1;
        }
    }

    fn expect(&mut self, want: char) -> Result<(), JsonError> {
        match self.next() {
            Some(c) if c == want => Ok(()),
            Some(c) => Err(JsonError::Unexpected(c)),
            None => Err(JsonError::Truncated),
        }
    }

    fn value(&mut self, depth: usize) -> Result<Json, JsonError> {
        if depth > MAX_DEPTH {
            return Err(JsonError::DepthLimit);
        }
        self.skip_ws();
        match self.peek() {
            None => Err(JsonError::Truncated),
            Some('{') => {
                self.pos += 1;
                let mut entries = Vec::new();
                self.skip_ws();
                if self.peek() == Some('}') {
                    self.pos += 1;
                    return Ok(Json::Obj(entries));
                }
                loop {
                    self.skip_ws();
                    let key = match self.value(depth + 1)? {
                        Json::Str(s) => s,
                        _ => return Err(JsonError::BadString),
                    };
                    self.skip_ws();
                    self.expect(':')?;
                    let val = self.value(depth + 1)?;
                    entries.push((key, val));
                    self.skip_ws();
                    match self.next() {
                        Some(',') => continue,
                        Some('}') => break,
                        Some(c) => return Err(JsonError::Unexpected(c)),
                        None => return Err(JsonError::Truncated),
                    }
                }
                Ok(Json::Obj(entries))
            }
            Some('[') => {
                self.pos += 1;
                let mut items = Vec::new();
                self.skip_ws();
                if self.peek() == Some(']') {
                    self.pos += 1;
                    return Ok(Json::Arr(items));
                }
                loop {
                    items.push(self.value(depth + 1)?);
                    self.skip_ws();
                    match self.next() {
                        Some(',') => continue,
                        Some(']') => break,
                        Some(c) => return Err(JsonError::Unexpected(c)),
                        None => return Err(JsonError::Truncated),
                    }
                }
                Ok(Json::Arr(items))
            }
            Some('"') => Ok(Json::Str(self.string()?)),
            Some('t') => self.literal("true", Json::Bool(true)),
            Some('f') => self.literal("false", Json::Bool(false)),
            Some('n') => self.literal("null", Json::Null),
            Some(c) if c == '-' || c.is_ascii_digit() => self.number(),
            Some(c) => Err(JsonError::Unexpected(c)),
        }
    }

    fn literal(&mut self, word: &str, value: Json) -> Result<Json, JsonError> {
        for want in word.chars() {
            match self.next() {
                Some(c) if c == want => {}
                Some(c) => return Err(JsonError::Unexpected(c)),
                None => return Err(JsonError::Truncated),
            }
        }
        Ok(value)
    }

    fn number(&mut self) -> Result<Json, JsonError> {
        let start = self.pos;
        while matches!(self.peek(), Some(c) if c == '-' || c == '+' || c == '.' || c == 'e' || c == 'E' || c.is_ascii_digit()) {
            self.pos += 1;
        }
        let token: String = self.chars[start..self.pos].iter().collect();
        token.parse::<f64>().map(Json::Num).map_err(|_| JsonError::BadNumber)
    }

    fn hex4(&mut self) -> Result<u32, JsonError> {
        let mut value = 0u32;
        for _ in 0..4 {
            let c = self.next().ok_or(JsonError::Truncated)?;
            let digit = c.to_digit(16).ok_or(JsonError::BadString)?;
            value = value * 16 + digit;
        }
        Ok(value)
    }

    fn string(&mut self) -> Result<String, JsonError> {
        self.expect('"')?;
        let mut out = String::new();
        loop {
            match self.next() {
                None => return Err(JsonError::Truncated),
                Some('"') => return Ok(out),
                Some('\\') => match self.next() {
                    None => return Err(JsonError::Truncated),
                    Some('"') => out.push('"'),
                    Some('\\') => out.push('\\'),
                    Some('/') => out.push('/'),
                    Some('b') => out.push('\u{0008}'),
                    Some('f') => out.push('\u{000C}'),
                    Some('n') => out.push('\n'),
                    Some('r') => out.push('\r'),
                    Some('t') => out.push('\t'),
                    Some('u') => {
                        let first = self.hex4()?;
                        if (0xD800..0xDC00).contains(&first) {
                            // High surrogate: a low one must follow.
                            if self.next() != Some('\\') || self.next() != Some('u') {
                                return Err(JsonError::BadString);
                            }
                            let second = self.hex4()?;
                            if !(0xDC00..0xE000).contains(&second) {
                                return Err(JsonError::BadString);
                            }
                            let combined = 0x10000 + ((first - 0xD800) << 10) + (second - 0xDC00);
                            out.push(char::from_u32(combined).ok_or(JsonError::BadString)?);
                        } else if (0xDC00..0xE000).contains(&first) {
                            return Err(JsonError::BadString);
                        } else {
                            out.push(char::from_u32(first).ok_or(JsonError::BadString)?);
                        }
                    }
                    Some(_) => return Err(JsonError::BadString),
                },
                Some(c) if (c as u32) < 0x20 => return Err(JsonError::BadString),
                Some(c) => out.push(c),
            }
        }
    }
}

/// Parses one JSON document; only whitespace may follow the value.
pub fn parse(text: &str) -> Result<Json, JsonError> {
    let mut parser = Parser { chars: text.chars().collect(), pos: 0 };
    let value = parser.value(0)?;
    parser.skip_ws();
    if parser.pos != parser.chars.len() {
        return Err(JsonError::TrailingData);
    }
    Ok(value)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn parses_manifest_like_document() {
        let doc = r#"{"id":"26.4","assets":123,"nested":{"arr":[1,true,null,"x\n",2.5]},"empty":{}}"#;
        let j = parse(doc).unwrap();
        assert_eq!(j.get("id").and_then(Json::as_str), Some("26.4"));
        assert_eq!(j.get("assets"), Some(&Json::Num(123.0)));
        let arr = j.get("nested").and_then(|n| n.get("arr")).and_then(Json::as_arr).unwrap();
        assert_eq!(arr.len(), 5);
        assert_eq!(arr[0], Json::Num(1.0));
        assert_eq!(arr[1], Json::Bool(true));
        assert_eq!(arr[2], Json::Null);
        assert_eq!(arr[3], Json::Str("x\n".to_string()));
        assert_eq!(arr[4], Json::Num(2.5));
        assert_eq!(j.get("empty"), Some(&Json::Obj(Vec::new())));
        assert_eq!(j.get("missing"), None);
    }

    #[test]
    fn parses_escapes_and_unicode() {
        assert_eq!(parse(r#""A""#).unwrap(), Json::Str("A".to_string()));
        assert_eq!(
            parse(r#""\ud83d\ude00""#).unwrap(),
            Json::Str("\u{1F600}".to_string())
        );
        assert_eq!(parse(r#""a\"b\\c\/d""#).unwrap(), Json::Str("a\"b\\c/d".to_string()));
        assert_eq!(parse("  -12.5e2  ").unwrap(), Json::Num(-1250.0));
    }

    #[test]
    fn rejects_malformed_documents() {
        assert_eq!(parse(""), Err(JsonError::Truncated));
        assert_eq!(parse("{"), Err(JsonError::Truncated));
        assert_eq!(parse("[1,"), Err(JsonError::Truncated));
        assert_eq!(parse("{}x"), Err(JsonError::TrailingData));
        assert!(matches!(parse(r#"{"a":}"#), Err(JsonError::Unexpected('}'))));
        assert!(matches!(parse("[1 2]"), Err(JsonError::Unexpected('2'))));
        assert_eq!(parse(r#""bad\q""#), Err(JsonError::BadString));
    }
}
