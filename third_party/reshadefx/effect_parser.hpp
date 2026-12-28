/*
 * Copyright (C) 2014 Patrick Mours
 * SPDX-License-Identifier: BSD-3-Clause
 */

#pragma once

#include "effect_symbol_table.hpp"
#include <map>
#include <set>

namespace reshadefx
{
	/// <summary>
	/// A parser for the ReShade FX shader language.
	/// </summary>
	class parser : symbol_table
	{
	public:
		// Define constructor explicitly because lexer class is not included here
		parser();
		~parser();

		/// <summary>
		/// Parses the provided source code and generate code for it.
		/// </summary>
		/// <param name="source">Source code string to parse.</param>
		/// <param name="backend">Code generation implementation to use.</param>
		/// <returns><see langword="true"/> if parsing was successfull, <see langword="false"/> otherwise.</returns>
		bool parse(std::string source, class codegen *backend);

		/// <summary>
		/// sopt addition: global 'static const' variables whose initial value is not a literal expression
		/// (only possible with symbolic macros) become named expressions: each use parses the initializer
		/// again, so the value stays an expression of the symbolic macros.
		/// </summary>
		bool sopt_named_expressions = false;

		/// <summary>
		/// sopt addition: plain HLSL (SM5 pixel shaders) instead of ReShade FX. cbuffer / tbuffer blocks declare
		/// their members as uniforms, Texture1D/2D/3D/Cube/2DArray objects become a texture plus an implicit
		/// sampler, SamplerState declarations are skipped, texture method calls (Sample, SampleLevel, Load,
		/// Gather, ...) become texture fetch intrinsics, register / packoffset annotations are skipped, and the
		/// function named sopt_hlsl_entry is the pixel shader entry point.
		/// </summary>
		bool sopt_hlsl = false;
		/// sopt: read HLSL's half as min16float, for files with half and float overloads of a function (half is a type
		/// of its own in DXC, also where it has 32 bits).
		bool sopt_hlsl_half = false;
		std::string sopt_hlsl_entry = "main";
		/// sopt: more HLSL entry points (plain HLSL without a main: found by signature)
		std::set<std::string> sopt_hlsl_entries;
		/// sopt: HLSL template function instances to define after their template ("name|T=float3|U=int"), and the
		/// ones a call needed that were missing (the caller parses the file again with them).
		std::set<std::string> sopt_template_instances, sopt_template_needed;
		/// sopt: where template functions are (source, first and last line): their text serves every instance
		std::vector<std::tuple<std::string, uint32_t, uint32_t>> sopt_template_spans;
		/// sopt (HLSL mode): the entry point is a compute shader when it has a [numthreads] attribute. Resources whose
		/// elements are read as Name[index] (textures, buffers, RW textures and typed RW buffers), and of those the
		/// buffers (filled while parsing).
		std::vector<std::string> sopt_hlsl_fetch_names;
		/// sopt (HLSL): resource arrays (bindless) and their number of brackets: Name[i].Sample(...) is one fetch
		std::map<std::string, unsigned int> sopt_hlsl_array_dims;
		std::vector<std::string> sopt_hlsl_buffer_names;

		/// <summary>
		/// sopt addition: parse a GLSL fragment or compute shader (#version 3xx / 4xx core, Vulkan GLSL): GLSL type names, qualifiers
		/// (layout, flat, precision), 'uniform samplerND x' as a texture plus a sampler named x, global 'in' / 'out'
		/// variables as parameters of the entry point sopt_hlsl_entry ('main', a pixel shader; gl_FragCoord as
		/// SV_Position), and the built-in functions named differently in ReShade FX (texture, texelFetch, mix,
		/// fract, mod, lessThan, ...). Only for the dataflow: regions keep the GLSL source text.
		/// </summary>
		bool sopt_glsl = false;
		/// sopt (GLSL mode): the samplers declared at global scope (their names are fetch calls' first argument).
		std::vector<std::string> sopt_glsl_samplers;

		/// <summary>
		/// Gets the list of error messages.
		/// </summary>
		const std::string &errors() const { return _errors; }

	private:
		void error(const location &location, unsigned int code, const std::string &message);
		void warning(const location &location, unsigned int code, const std::string &message);

		void backup();
		void restore();

		bool peek(char tok) const { return _token_next.id == static_cast<tokenid>(tok); }
		bool peek(tokenid tokid) const { return _token_next.id == tokid; }
		void consume();
		void consume_until(char tok) { return consume_until(static_cast<tokenid>(tok)); }
		void consume_until(tokenid tokid);
		bool accept(char tok) { return accept(static_cast<tokenid>(tok)); }
		bool accept(tokenid tokid);
		bool expect(char tok) { return expect(static_cast<tokenid>(tok)); }
		bool expect(tokenid tokid);

		bool accept_symbol(std::string &identifier, scoped_symbol &symbol);
		bool accept_type_class(type &type);
		bool accept_type_qualifiers(type &type);
		bool accept_unary_op();
		bool accept_postfix_op();
		bool peek_multary_op(unsigned int &precedence) const;
		bool accept_assignment_op();

		bool parse_top(bool &parse_success);
		bool parse_struct();
		bool parse_function(type type, std::string name, shader_type stype, int num_threads[3]);
		bool parse_variable(type type, std::string name, bool global = false);
		bool parse_technique();
		bool parse_technique_pass(pass &info);
		bool parse_type(type &type);
		bool parse_array_length(type &type);
		bool parse_expression(expression &expression);
		bool parse_expression_unary(expression &expression);
		bool parse_expression_multary(expression &expression, unsigned int precedence = 0);
		bool parse_expression_assignment(expression &expression);
		bool parse_annotations(std::vector<annotation> &annotations);
		bool parse_statement(bool scoped);
		bool parse_statement_block(bool scoped);

		std::string _errors;

		class lexer *_lexer = nullptr;
		class codegen *_codegen = nullptr;

		token _token;
		token _token_next;
		token _token_backup;

		std::vector<std::pair<std::string, location>> _sopt_named; // sopt: initializer text and location

		// sopt: HLSL mode helpers (see sopt_hlsl)
		bool sopt_parse_text(const std::string &text, const location &loc, expression *exp, bool statements = false);
		bool sopt_skip_parens();
		bool sopt_hlsl_declaration(bool &handled, bool &parse_success);
		struct sopt_resource
		{
			std::string name;
			unsigned int dimension = 2;
			unsigned int rows = 4;   // element components
			char kind = 't';         // 't' texture / buffer, 'u' RW texture / buffer, 'g' struct buffer, 'b' byte address buffer
			char base = 'f';         // element base type: 'f', 'i', 'u' (0 for a struct)
			bool buffer = false;
			unsigned int array_dims = 0; // Name[] / Name[N] (bindless): every element reads the one stand-in
			std::string element;         // the element type's text (float4 unless given)
		};
		bool sopt_skip_brackets(unsigned int *count = nullptr);
		bool sopt_enum_declaration();
		std::unordered_map<std::string, std::string> _sopt_typed_loads; // Load<T>: T -> its stand-in global
		bool sopt_argument_texts(char close, std::vector<std::string> &args);
		std::string sopt_expression_text();
		bool sopt_hlsl_resource_access(const sopt_resource &res, const location &loc, expression &exp);
		bool sopt_hlsl_interlocked(const std::string &name, const std::vector<std::string> &args, const location &loc, expression &exp);
		static bool sopt_hlsl_intrinsic_name(const std::string &name);
		bool sopt_hlsl_intrinsic(const std::string &name, const location &loc, expression &exp);
		std::vector<sopt_resource> _sopt_resources; // HLSL resource objects
		// Resources and samplers as values (parameters, returns, locals, struct members): uint handles whose type's
		// struct_definition is 1 + their shape's index here; a method or index on one reads the shape's stand-in.
		static bool sopt_resource_word(const std::string &word);
		bool sopt_template_text(std::string &text);
		sopt_resource sopt_resource_shape(const std::string &word, const std::string &element) const;
		static std::string sopt_resource_text(const sopt_resource &res);
		bool sopt_declare_standins(const sopt_resource &res, const location &loc);
		std::string _sopt_raw_name; // see sopt_parse_raw
		type _sopt_list_target = {}; // the variable a brace list initializes (parse_variable)
		bool _sopt_wave_declared = false; // the wave intrinsics' stand-ins (sopt_hlsl_intrinsic)
		bool sopt_parse_raw(const std::string &text, const location &loc, expression *exp, const std::string &raw);
		bool sopt_parse_global(const std::string &text, const location &loc);
		uint32_t sopt_handle_shape(sopt_resource res, const location &loc);
		void sopt_handle_value(uint32_t shape, const location &loc, expression &exp);
		std::vector<sopt_resource> _sopt_shapes;
		std::vector<uint32_t> _sopt_decl_dims; // inner dimensions of the last multi-dimensional array declared
		bool sopt_fill(expression &initializer, const type &target);
		std::unordered_map<std::string, uint32_t> _sopt_shape_keys;
		std::unordered_map<std::string, unsigned int> _sopt_sampler_names; // skipped sampler declarations: array dims

		// sopt: GLSL mode helpers (see sopt_glsl)
		bool sopt_glsl_type(const std::string &name, type &type);
		// HLSL typedef and enum names (typedef float3 Color;), plain and with their namespace (RayType::Enum)
		std::unordered_map<std::string, type> _sopt_typedefs;
		// HLSL 2021 structs with functions (WickedEngine's SH::L1): static members are globals in a namespace named
		// after the struct; member functions are parsed once the outermost struct is complete, a method with an
		// 'inout S __sopt_this' first parameter (members read through it, obj.f(a) calls S::f(copy of obj, a)).
		struct sopt_deferred { std::string scope, text, this_struct; location loc; };
		std::vector<sopt_deferred> _sopt_deferred;
		int _sopt_struct_depth = 0;
		std::unordered_map<std::string, std::set<std::string>> _sopt_methods;  // qualified struct name -> methods
		std::unordered_map<uint32_t, std::string> _sopt_struct_names;  // struct id -> qualified name ("::SH::L1")
		std::string _sopt_this_struct;  // the struct whose method is being parsed
		unsigned int _sopt_temp_count = 0;
		bool _sopt_this_written = false;
		// HLSL template functions by name: their text, template parameters and each function parameter's type text
		struct sopt_template { std::vector<std::string> params, param_types; std::string text; location loc; };
		std::unordered_map<std::string, std::vector<sopt_template>> _sopt_templates;
		bool sopt_template_declaration();
		bool sopt_template_request(const std::string &identifier, const std::vector<expression> &arguments);  // a store to __sopt_this was emitted (the method changes its object)
		void sopt_store(const expression &chain, uint32_t value);
		bool sopt_struct_member(const std::string &struct_name, bool &handled);
		bool sopt_run_deferred();
		bool sopt_out_of_line(size_t start, const location &loc);
		bool sopt_enter_scope_text(const std::string &scope, const std::string &text, const location &loc, const std::string &this_struct);
		bool sopt_this_member(const std::string &identifier, const scoped_symbol &symbol, const location &loc, expression &exp, bool &handled);
		bool sopt_method_call(const std::string &name, const location &loc, expression &exp, char close = ')');
		bool sopt_sizeof(const type &t, uint32_t &size);
		token sopt_peek_second() const;
		void sopt_skip_stage_modifiers();
		static bool sopt_ray_constant(const std::string &name, uint32_t &value);
		bool sopt_truncate_matrix(expression &exp, const type &to, const location &loc);
		bool sopt_emit_call(const reshadefx::location &location, const std::string &identifier, scoped_symbol symbol, std::vector<expression> &arguments, expression &exp, bool precise);
		bool sopt_glsl_declaration(bool &handled, bool &parse_success);
		static bool sopt_glsl_intrinsic_name(const std::string &name);
		bool sopt_glsl_intrinsic(const std::string &name, const location &loc, expression &exp);
		bool sopt_glsl_matrix_mul(const expression &a, const expression &b, expression &exp);
		struct sopt_glsl_io
		{
			std::string name, type_text, semantic;
			location loc;
			bool out = false;
			unsigned int interpolation = 0; // type qualifiers (q_nointerpolation, q_noperspective, q_centroid)
		};
		std::vector<sopt_glsl_io> _sopt_glsl_io; // global in / out variables of the entry point
		std::vector<std::pair<std::string, unsigned int>> _sopt_glsl_sampler_dims; // sampler name, dimension
		bool _sopt_glsl_plain_atan = false; // the next 'atan' is ReShade FX's own (one-argument atan rewritten to itself)
		bool _sopt_glsl_compute = false; // 'layout(local_size_x ...) in;' seen: main is a compute shader
		int _sopt_glsl_threads[3] = { 1, 1, 1 }; // its local size (1 where a specialization constant sets it)

		std::vector<uint32_t> _loop_break_target_stack;
		std::vector<uint32_t> _loop_continue_target_stack;
	};
}

// sopt: the SM 6 wave / quad intrinsic of this name (its canonical spelling), or null.
const char *sopt_wave_op_name(const std::string &name);
