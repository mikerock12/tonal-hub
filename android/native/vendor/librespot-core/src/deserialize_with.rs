use base64::Engine;
use base64::prelude::BASE64_STANDARD;
use protobuf::MessageFull;
use serde::de::{DeserializeOwned, Error, Unexpected};
use serde::{Deserialize, Deserializer};
use serde_json::Value;

const IGNORE_UNKNOWN: protobuf_json_mapping::ParseOptions = protobuf_json_mapping::ParseOptions {
    ignore_unknown_fields: true,
    _future_options: (),
};

fn parse_value_to_msg<T: MessageFull>(
    value: &Value,
) -> Result<T, protobuf_json_mapping::ParseError> {
    let parse = |value: &Value| {
        protobuf_json_mapping::parse_from_str_with_options::<T>(&value.to_string(), &IGNORE_UNKNOWN)
    };
    parse(value).or_else(|why| {
        // Tonal: one odd field used to drop the whole song without a trace
        warn!("repairing a message with unexpected fields: {why}");
        let mut value = value.clone();
        repair(&mut value);
        parse(&value).or_else(|_| parse(&essentials(&value))).map_err(|_| why)
    })
}

/// Drops `null` and turns the numbers and booleans of a metadata map into text
fn repair(value: &mut Value) {
    match value {
        Value::Array(rows) => {
            rows.retain(|row| !row.is_null());
            rows.iter_mut().for_each(repair);
        }
        Value::Object(fields) => {
            fields.retain(|_, field| !field.is_null());
            for (name, field) in fields.iter_mut() {
                match field {
                    Value::Object(metadata) if name == "metadata" => {
                        metadata.retain(|_, entry| !entry.is_null());
                        for entry in metadata.values_mut().filter(|entry| !entry.is_string()) {
                            *entry = Value::String(entry.to_string());
                        }
                    }
                    field => repair(field),
                }
            }
        }
        _ => (),
    }
}

/// What identifies a track, a context and its pages
fn essentials(value: &Value) -> Value {
    match value {
        Value::Array(rows) => rows.iter().map(essentials).collect(),
        Value::Object(fields) => Value::Object(
            fields
                .iter()
                .filter_map(|(name, field)| match (name.as_str(), field) {
                    ("uri" | "uid" | "provider" | "url", Value::String(_)) => {
                        Some((name.clone(), field.clone()))
                    }
                    ("metadata", Value::Object(_)) => Some((name.clone(), field.clone())),
                    ("pages" | "tracks", Value::Array(_)) => {
                        Some((name.clone(), essentials(field)))
                    }
                    _ => None,
                })
                .collect(),
        ),
        _ => Value::Null,
    }
}

/// The default for a missing, null or unexpected value that isn't needed to act
pub fn lenient<'de, T, D>(de: D) -> Result<T, D::Error>
where
    T: DeserializeOwned + Default,
    D: Deserializer<'de>,
{
    let v: Value = Deserialize::deserialize(de)?;
    Ok(serde_json::from_value(v).unwrap_or_default())
}

/// Text that some devices send as a boolean or a number
pub fn lenient_text<'de, D>(de: D) -> Result<Option<String>, D::Error>
where
    D: Deserializer<'de>,
{
    Ok(match Deserialize::deserialize(de)? {
        Value::String(text) => Some(text),
        value @ (Value::Bool(_) | Value::Number(_)) => Some(value.to_string()),
        _ => None,
    })
}

pub fn lenient_proto<'de, T, D>(de: D) -> Result<T, D::Error>
where
    T: MessageFull,
    D: Deserializer<'de>,
{
    let v: Value = Deserialize::deserialize(de)?;
    Ok(parse_value_to_msg(&v).unwrap_or_default())
}

pub fn base64_proto<'de, T, D>(de: D) -> Result<Option<T>, D::Error>
where
    T: MessageFull,
    D: Deserializer<'de>,
{
    let v: String = Deserialize::deserialize(de)?;
    let bytes = BASE64_STANDARD
        .decode(v)
        .map_err(|e| Error::custom(e.to_string()))?;

    T::parse_from_bytes(&bytes).map(Some).map_err(Error::custom)
}

pub fn json_proto<'de, T, D>(de: D) -> Result<T, D::Error>
where
    T: MessageFull,
    D: Deserializer<'de>,
{
    let v: Value = Deserialize::deserialize(de)?;
    parse_value_to_msg(&v).map_err(Error::custom)
}

pub fn option_json_proto<'de, T, D>(de: D) -> Result<Option<T>, D::Error>
where
    T: MessageFull,
    D: Deserializer<'de>,
{
    let v: Value = Deserialize::deserialize(de)?;
    if v.is_null() {
        return Ok(None);
    }
    parse_value_to_msg(&v).map(Some).map_err(Error::custom)
}

pub fn vec_json_proto<'de, T, D>(de: D) -> Result<Vec<T>, D::Error>
where
    T: MessageFull,
    D: Deserializer<'de>,
{
    let v: Value = Deserialize::deserialize(de)?;
    let array = match v {
        Value::Array(array) => array,
        Value::Null => return Ok(Vec::new()),
        _ => return Err(Error::custom("the value wasn't an array")),
    };

    let res = array
        .iter()
        .flat_map(parse_value_to_msg)
        .collect::<Vec<T>>();

    Ok(res)
}

pub fn boxed<'de, T, D>(de: D) -> Result<Box<T>, D::Error>
where
    T: Deserialize<'de>,
    D: Deserializer<'de>,
{
    let v: T = Deserialize::deserialize(de)?;
    Ok(Box::new(v))
}

pub fn bool_from_string<'de, D>(de: D) -> Result<bool, D::Error>
where
    D: Deserializer<'de>,
{
    match String::deserialize(de)?.as_ref() {
        "true" => Ok(true),
        "false" => Ok(false),
        other => Err(Error::invalid_value(
            Unexpected::Str(other),
            &"true or false",
        )),
    }
}
