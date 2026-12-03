;; A browser/Node engine-managed object containing the embedding's i64 token.
(module
  (type $handle (struct (field i64)))
  (func (export "wrap") (param $bits i64) (result (ref $handle))
    (struct.new $handle (local.get $bits)))
  (func (export "unwrap") (param $h (ref $handle)) (result i64)
    (struct.get $handle 0 (local.get $h))))
