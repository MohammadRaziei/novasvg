#pragma once

// connective/nanobind.hpp: the nanobind backend of connective/dispatch.hpp.
//
// A project says how each kind of data is seen from Python by specialising
//     template <> struct connective::nanobind_backend::kind<K> { ... };
// with, for the kind K:
//     using const_arg    = the parameter type of an overload that only reads K;
//     using mutable_arg  = the parameter type of an overload that changes K (a non-const reference, or a writable array);
//     using mutable_ret  = what that overload gives back to Python: the argument itself (a reference, or the array);
//     static constexpr auto policy = nanobind::rv_policy::none (or automatic): how a returned reference becomes a Python
//                                    object; `auto`, because nanobind wants a compile-time tag, not an rv_policy value;
//     static auto mutable_holder(mutable_arg) -> an object with get() -> K&  (a view of the array, for example);
//     struct const_holder: made from a const_arg, with get() -> const K&;
//     static mutable_ret give_back(mutable_arg).
// A kind that a function can give back as a NEW value (a lambda with a `const auto&` first parameter returns it by value)
// has, besides the above (only const_arg and const_holder are needed to read it):
//     using new_ret = the type of the Python object made: a nanobind::ndarray<nanobind::numpy, T> that owns its memory
//                     (a capsule), or the class itself, returned by value;
//     static constexpr auto new_policy = nanobind::rv_policy::automatic (or move): the policy of that return;
//     static new_ret wrap(K&&): makes the Python object from the value (called with the GIL held). It may instead (or
//                     as well: this one is tried first) be `wrap(K&&, const H& like)`, where `like` is the const_holder of the
//                     argument: a result that has the shape of the argument (a one-channel array of shape (H, W, 1)) can ask it.
// A kind that is only ever a result needs just these three.
// An array parameter is spelled connective::strict<nanobind::ndarray<...>>: it is received without conversion (a float64
// array does not become a uint8 one, nor a non-contiguous array a contiguous copy).
// and, for an enum E, by specialising connective::enum_names<E> (see dispatch.hpp). An enum is then given by its name
// (any case) or as the enum itself; an unknown name raises ValueError with the message of from_name.

#include <cctype>
#include <cstdint>
#include <vector>
#include <string>
#include <type_traits>

#include <nanobind/nanobind.h>
#include <nanobind/stl/string.h>

// Ready-made kinds, so that a project writes no more than it must:
//     - a number (int, double, bool, ...) is a kind for the RESULT of a function (an Otsu level, a count): nothing to write;
//     - connective::array_kind<Traits, T>: a matrix type of the project as a numpy array of T (see below); a third parameter
//       selects the framework of the arrays (a nanobind framework: nanobind::numpy by default); connective::own_array gives
//       connective's own `Array`: a view of the memory of the result (no copy) with the buffer protocol (memoryview, and
//       numpy.asarray when the user has numpy), DLPack (`__dlpack__`: torch.from_dlpack, numpy.from_dlpack, jax...) and
//       `.numpy()` to convert on request, as a PyTorch tensor does; nothing imports numpy until `.numpy()` is called;
//     - connective::class_kind<T>: a class of the project that nanobind binds (a graph, an image) as a kind, in one line.

#include <cstddef>
#include <stdexcept>
#include <type_traits>
#include <utility>

#include <nanobind/ndarray.h>

#include "dispatch.hpp"

namespace connective {

// The framework of the arrays a kind makes (array_kind's third parameter): connective's own `Array`, which needs no NumPy.
//
// What nanobind offers without a framework does not do: `nanobind::ndarray<T>` gives Python a bare DLPack capsule (no buffer, no
// methods) and `nanobind::memview` a `memoryview` (no DLPack, nothing to convert with). An Array is a view of the memory of the
// result, which an owner keeps alive (no copy), and it has
//     - the buffer protocol: memoryview(x), bytes(x), numpy.asarray(x) (no copy) and whatever else reads a buffer;
//     - DLPack: `x.__dlpack__()` and `x.__dlpack_device__()`: torch.from_dlpack(x), numpy.from_dlpack(x), jax... (no copy);
//     - `x.numpy()`: numpy.asarray(x) on request, an ImportError that says so when numpy is not installed;
//     - shape, strides (in bytes), ndim, size, itemsize, nbytes, dtype ("float64"), format, tolist(), x[i, j], x[i, j] = v.
// It is also what a function receives back: an Array is a buffer, so a kind made with strict<nanobind::ndarray<...>> reads it.
// The class is registered once, by the first call of make_array (in any module that uses connective: the type is shared);
// `inline namespace v1` is the version of its layout: a change of the layout changes the name.
struct own_array {};

inline namespace v1 {
struct array {
    nanobind::object owner;             // keeps the memory alive
    void* data = nullptr;
    std::vector<std::size_t> shape;
    std::vector<std::int64_t> strides;  // in elements
    nanobind::dlpack::dtype dtype{};
    nanobind::object view;              // a memoryview of the same memory: the buffer protocol of the array is its
};
}  // namespace v1

namespace detail {
inline std::string array_dtype_name(nanobind::dlpack::dtype dt) {
    using code = nanobind::dlpack::dtype_code;
    const char* kind = "unknown";
    if (dt.code == static_cast<std::uint8_t>(code::Int)) kind = "int";
    else if (dt.code == static_cast<std::uint8_t>(code::UInt)) kind = "uint";
    else if (dt.code == static_cast<std::uint8_t>(code::Float)) kind = "float";
    else if (dt.code == static_cast<std::uint8_t>(code::Bfloat)) kind = "bfloat";
    else if (dt.code == static_cast<std::uint8_t>(code::Complex)) kind = "complex";
    else if (dt.code == static_cast<std::uint8_t>(code::Bool)) return "bool";
    return std::string(kind) + std::to_string(dt.bits);
}

inline std::size_t array_size(const array& a) {
    std::size_t n = 1;
    for (std::size_t d : a.shape) n *= d;
    return n;
}

// the buffer of an Array is the buffer of its memoryview (which keeps the memory alive, not the Array)
inline int array_getbuffer(PyObject* self, Py_buffer* view, int flags) {
    return PyObject_GetBuffer(nanobind::inst_ptr<array>(self)->view.ptr(), view, flags);
}

inline void ensure_array_type() {
    namespace nb = nanobind;
    if (nb::type<array>().is_valid()) return;
    static PyType_Slot slots[] = {{Py_bf_getbuffer, reinterpret_cast<void*>(&array_getbuffer)}, {0, nullptr}};
    nb::module_ scope = nb::steal<nb::module_>(PyModule_New("connective"));  // the `__module__` of Array
    nb::class_<array>(scope, "Array", nb::type_slots(slots))
        .def_prop_ro("shape", [](const array& a) {
            nb::list l;
            for (std::size_t d : a.shape) l.append(d);
            return nb::tuple(l);
        })
        .def_prop_ro("strides", [](const array& a) {  // in bytes, as memoryview and numpy say
            nb::list l;
            for (std::int64_t s : a.strides) l.append(s * (a.dtype.bits / 8));
            return nb::tuple(l);
        })
        .def_prop_ro("ndim", [](const array& a) { return a.shape.size(); })
        .def_prop_ro("size", [](const array& a) { return array_size(a); })
        .def_prop_ro("itemsize", [](const array& a) { return std::size_t(a.dtype.bits / 8); })
        .def_prop_ro("nbytes", [](const array& a) { return array_size(a) * (a.dtype.bits / 8); })
        .def_prop_ro("dtype", [](const array& a) { return array_dtype_name(a.dtype); })
        .def_prop_ro("format", [](const array& a) { return a.view.attr("format"); })
        .def("tolist", [](const array& a) { return a.view.attr("tolist")(); })
        .def("memoryview", [](const array& a) { return a.view; })
        .def("numpy", [](nb::handle self) -> nb::object {
            nb::object numpy;
            try {
                numpy = nb::module_::import_("numpy");
            } catch (const nb::python_error&) {
                throw nb::import_error(
                    "NumPy is not installed, and .numpy() needs it. The array itself does not: memoryview(x), x.tolist() and "
                    "DLPack (torch.from_dlpack(x)) work without it.");
            }
            return numpy.attr("asarray")(self);  // a view of the same memory
        })
        .def("__dlpack__", [](const array& a, nb::args, nb::kwargs) {  // stream, max_version... : the memory is on the CPU
            return nb::cast(nb::ndarray<>(a.data, a.shape.size(), a.shape.data(), a.owner, a.strides.data(), a.dtype));
        })
        .def("__dlpack_device__", [](const array&) { return nb::make_tuple(1, 0); })  // (kDLCPU, 0)
        .def("__len__", [](const array& a) {
            if (a.shape.empty()) throw nb::type_error("len() of a 0-d Array");
            return a.shape[0];
        })
        .def("__getitem__", [](const array& a, nb::handle key) { return nb::object(a.view[key]); })
        .def("__setitem__", [](array& a, nb::handle key, nb::handle value) { a.view[key] = value; })
        .def("__repr__", [](const array& a) {
            std::string shape;
            for (std::size_t i = 0; i < a.shape.size(); ++i) shape += (i ? ", " : "") + std::to_string(a.shape[i]);
            if (a.shape.size() == 1) shape += ",";
            return "Array(shape=(" + shape + "), dtype=" + array_dtype_name(a.dtype) + ")";
        });
    // nothing else holds the module, and the type lives no longer than it: with no Array alive the collector would free
    // both, even in the middle of make_array (std::bad_cast). So it is kept for the life of the process.
    (void)scope.release();
}
}  // namespace detail

// An Array over `data` (a view: `owner` is kept alive by it) of `ndim` dimensions of `shape` elements, with `strides` in
// elements (null: C order). T may be const: the memoryview is then read-only. For a kind that makes its own result (a matrix of
// the project that is not (H, W, C), a column-major one with strides). Called with the GIL held.
template <class T>
nanobind::object make_array(T* data, std::size_t ndim, const std::size_t* shape, nanobind::handle owner,
                            const std::int64_t* strides = nullptr) {
    using U = std::remove_const_t<T>;
    detail::ensure_array_type();
    array a;
    a.owner = nanobind::borrow(owner);
    a.data = const_cast<U*>(data);
    a.shape.assign(shape, shape + ndim);
    if (strides != nullptr) {
        a.strides.assign(strides, strides + ndim);
    } else {  // C order
        a.strides.assign(ndim, 1);
        for (std::size_t i = ndim; i > 1; --i) a.strides[i - 2] = a.strides[i - 1] * std::int64_t(shape[i - 1]);
    }
    a.dtype = nanobind::dtype<U>();
    a.view = nanobind::cast(nanobind::ndarray<nanobind::memview, T>(data, ndim, shape, owner, strides));
    return nanobind::cast(std::move(a));
}

namespace detail {
template <class T, class Framework>
struct ndarray_of {
    using type = nanobind::ndarray<Framework, T>;
};
template <class T>
struct ndarray_of<T, own_array> {
    using type = nanobind::object;
};
}  // namespace detail

struct nanobind_backend {
    template <class K, class = void>
    struct kind;  // specialised by the project

    using gil_release = nanobind::gil_scoped_release;

    template <class Cls, class K>
    static constexpr bool is_class_of = std::is_same_v<typename Cls::Type, K>;

    // A Python RuntimeWarning (an error under -W error, which is how the tests of a project run).
    static void warn(const std::string& message) {
        if (PyErr_WarnEx(PyExc_RuntimeWarning, message.c_str(), 1) < 0) throw nanobind::python_error();
    }

    // The module function. `first` is the descriptor of the data parameter (a nanobind arg, with no default). That the
    // data is not converted from another type is not done here, but by the type of the parameter: strict<...>.
    template <class Kind, class Scope, class Fn, class First, class... Extra>
    static void def_function(Scope& scope, const char* name, Fn& fn, const First& first, const Extra&... extra) {
        scope.def(name, fn, first, extra..., Kind::policy);
    }

    // The method of a class: the data parameter is `self`, so it has no descriptor.
    template <class Kind, class Cls, class Fn, class... Extra>
    static void def_method(Cls& cls, const char* name, Fn& fn, const Extra&... extra) {
        cls.def(name, fn, extra..., Kind::policy);
    }
};

template <>
struct backend_of<nanobind::module_> {
    using type = nanobind_backend;
};

// A number is a kind that a function can only give back: an int or a double or a bool is the Python number.
template <class K>
struct nanobind_backend::kind<K, std::enable_if_t<std::is_arithmetic_v<K>>> {
    using new_ret = K;
    static constexpr auto new_policy = nanobind::rv_policy::automatic;
    static K wrap(K&& value) { return value; }
};

// A matrix type of the project as a numpy array of T, in one line:
//     template <> struct connective::nanobind_backend::kind<my::mat8u> : connective::array_kind<my_traits, std::uint8_t> {};
// `Traits` says what the project's matrix is, with, for the element type T:
//     template <class T> using matrix = the matrix of T (a view of memory, or an owner: a view must not own the memory);
//     template <class T, class A> static matrix<T> view(const A& array)
//             a matrix that is a VIEW of the memory of a nanobind::ndarray (const or not) of shape (H, W) or (H, W, C); it checks
//             the shape and throws what it likes (std::invalid_argument is a ValueError);
//     template <class T> static T* data(matrix<T>&); static std::size_t height / width / channels(const matrix<T>&);
//     static bool empty(const matrix<T>&).
// The kind then has: the argument that is only read or that is changed (strict: a C-contiguous numpy array of exactly the
// type T, a read-only one for reading), and, for a function that gives back a NEW matrix, an owning array: the matrix moves to
// the heap and a capsule frees it with the array. The array has the shape of the argument: (H, W) for (H, W) and (H, W, 1)
// for (H, W, 1) when the matrix has one channel, and (H, W, C) when it has more (wrap(R&&, const holder&); without the
// holder, wrap(R&&): (H, W) for one channel).
template <class Traits, class T, class Framework = nanobind::numpy>
struct array_kind {
    using matrix = typename Traits::template matrix<T>;
    using array_rw = strict<nanobind::ndarray<T, nanobind::c_contig, nanobind::device::cpu>>;
    using array_ro = strict<nanobind::ndarray<const T, nanobind::c_contig, nanobind::device::cpu>>;
    using const_arg = array_ro;
    using mutable_arg = array_rw;
    using mutable_ret = array_rw;
    static constexpr auto policy = nanobind::rv_policy::automatic;

    struct holder {
        matrix m;
        matrix& get() { return m; }
    };
    struct const_holder {
        matrix m;
        bool three_d;  // the argument is (H, W, C): a result of one channel is (H, W, 1) too
        explicit const_holder(const array_ro& a) : m(Traits::template view<T>(a.value)), three_d(a.value.ndim() == 3) {}
        const matrix& get() { return m; }
    };
    static holder mutable_holder(const array_rw& a) { return holder{Traits::template view<T>(a.value)}; }
    static array_rw give_back(const array_rw& a) { return a; }

    using new_ret = typename detail::ndarray_of<T, Framework>::type;
    static constexpr auto new_policy = nanobind::rv_policy::automatic;
    static new_ret make(matrix&& m, bool three_d) {
        if (Traits::empty(m)) throw std::runtime_error("the result is empty");
        const std::size_t shape[3] = {Traits::height(m), Traits::width(m), Traits::channels(m)};
        const std::size_t ndim = three_d || shape[2] != 1 ? 3 : 2;
        auto* owned = new matrix(std::move(m));
        nanobind::capsule owner(owned, [](void* p) noexcept { delete static_cast<matrix*>(p); });
        if constexpr (std::is_same_v<Framework, own_array>) {
            return make_array<T>(Traits::data(*owned), ndim, shape, owner);
        } else {
            return new_ret(Traits::data(*owned), ndim, shape, owner);
        }
    }

    template <class H, class = decltype(std::declval<const H&>().three_d)>
    static new_ret wrap(matrix&& m, const H& like) {
        return make(std::move(m), like.three_d);
    }
    static new_ret wrap(matrix&& m) { return make(std::move(m), false); }
};

// A class of the project that nanobind binds (nanobind::class_<T>) as a kind, in one line:
//     template <> struct connective::nanobind_backend::kind<my::Graph> : connective::class_kind<my::Graph> {};
// A function that changes its argument gets the Python object itself and gives it back (so calls chain); one that makes a new
// value returns a T by value (T needs a move constructor), which becomes a new Python object. The class has nothing to do
// with arrays: no `three_d`, no shape; a kind with something special (a result that looks at its argument) writes its own.
template <class T>
struct class_kind {
    using const_arg = const T&;
    using mutable_arg = T&;
    using mutable_ret = T&;
    static constexpr auto policy = nanobind::rv_policy::none;
    struct holder {
        T& ref;
        T& get() { return ref; }
    };
    struct const_holder {
        const T& ref;
        explicit const_holder(const T& r) : ref(r) {}
        const T& get() { return ref; }
    };
    static holder mutable_holder(T& x) { return holder{x}; }
    static T& give_back(T& x) { return x; }

    using new_ret = T;
    static constexpr auto new_policy = nanobind::rv_policy::automatic;
    static T wrap(T&& x) { return std::move(x); }
};

}  // namespace connective

namespace nanobind {
namespace detail {

// An enum as a name or as the enum itself. NOT noexcept: a bad name throws std::invalid_argument, which nanobind turns
// into ValueError (checked with nanobind 3.1; a noexcept from_python would terminate the process instead).
template <class E>
struct type_caster<connective::named<E>> {
    NB_TYPE_CASTER(connective::named<E>, make_caster<E>::Name + const_name(" | str"))

    bool from_python(handle src, uint8_t, cleanup_list*) {
        if (isinstance<E>(src)) {
            value.value = cast<E>(src);
            return true;
        }
        if (!PyUnicode_Check(src.ptr())) return false;
        std::string name = cast<std::string>(src);
        for (char& c : name) c = char(std::tolower(static_cast<unsigned char>(c)));
        value.value = connective::enum_names<E>::from_name(name);
        return true;
    }

    static handle from_cpp(const connective::named<E>&, rv_policy, cleanup_list*) noexcept { return handle(); }
};

// A parameter without implicit conversion: the type caster of T, with the conversion flag taken away. What is given back
// to Python is what T gives back (for an array that came from Python, that very object).
template <class T>
struct type_caster<connective::strict<T>> {
    using Inner = make_caster<T>;
    NB_TYPE_CASTER(connective::strict<T>, Inner::Name)

    bool from_python(handle src, uint8_t flags, cleanup_list* cleanup) noexcept {
        flags &= ~static_cast<uint8_t>(cast_flags::convert);
        Inner inner;
        if (!inner.from_python(src, flags, cleanup)) return false;
        value.value = static_cast<T&>(inner);
        return true;
    }

    static handle from_cpp(const connective::strict<T>& v, rv_policy policy, cleanup_list* cleanup) noexcept {
        return Inner::from_cpp(v.value, policy, cleanup);
    }
};

}  // namespace detail
}  // namespace nanobind
