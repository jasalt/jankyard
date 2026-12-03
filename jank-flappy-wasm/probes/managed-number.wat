;; Link directly to two exports of the real memory64 Jank C API.
(module
  (type $number (struct (field i64)))
  (import "jank" "jank_integer_create" (func $box (param i64) (result i64)))
  (import "jank" "jank_to_integer" (func $unbox (param i64) (result i64)))
  (func (export "make") (param $v i32) (result (ref $number))
    (struct.new $number (call $box (i64.extend_i32_s (local.get $v)))))
  (func (export "read") (param $n (ref $number)) (result i64)
    (call $unbox (struct.get $number 0 (local.get $n)))))
