#include "../header/instance.h"
#include <fstream>
#include <sstream>
#include <iostream>
#include <limits>
#include <numeric>
#include <cmath>
#include <algorithm>
#include <stdexcept> // Thêm để dùng runtime_error

std::string getInstanceName(const std::string &path)
{
    // Lấy phần sau dấu '/' cuối cùng
    size_t slash = path.rfind('/');
    std::string filename = (slash == std::string::npos) ? path : path.substr(slash + 1);

    // Bỏ phần extension (.txt)
    size_t dot = filename.rfind('.');
    return (dot == std::string::npos) ? filename : filename.substr(0, dot);
}
namespace scheduling
{

    // --- Định nghĩa hàm đọc instance (đã sửa đổi) ---
    bool ReadInstanceFromFile(const std::string &filename, InstanceData &out_data)
    {

        std::ifstream infile(filename);
        if (!infile.is_open())
        {
            std::cerr << "Error: Cannot open instance file: " << filename << std::endl;
            return false;
        }

        out_data = InstanceData();                     // Reset về trạng thái mặc định
        out_data.filepath = filename;                  // Lưu tên file vào instance data
        out_data.ins_name = getInstanceName(filename); // Lấy tên instance từ tên file
        std::string line;
        int line_num = 0; // Theo dõi số dòng để báo lỗi chính xác hơn

        try
        {
            // Hàm tiện ích để đọc dòng tiếp theo, bỏ qua chú thích và dòng trống
            auto get_next_meaningful_line = [&]() -> std::string
            {
                std::string current_line;
                while (std::getline(infile, current_line))
                {
                    line_num++;
                    // Bỏ qua dòng trống hoặc dòng chú thích (nếu có)
                    if (current_line.empty() || current_line[0] == '#')
                    {
                        continue;
                    }
                    // Xóa khoảng trắng đầu/cuối dòng (tùy chọn nhưng hữu ích)
                    current_line.erase(0, current_line.find_first_not_of(" \t\n\r\f\v"));
                    current_line.erase(current_line.find_last_not_of(" \t\n\r\f\v") + 1);
                    if (!current_line.empty())
                    { // Kiểm tra lại sau khi xóa khoảng trắng
                        return current_line;
                    }
                }
                // Nếu không còn dòng nào, trả về chuỗi rỗng để báo hiệu kết thúc file
                return "";
                // Hoặc ném lỗi nếu việc kết thúc file ở đây là bất thường
                // throw std::runtime_error("Unexpected end of file while seeking data line after line " + std::to_string(line_num));
            };

            // --- Xử lý đọc theo định dạng mới ---

            // 1. Đọc số lượng máy
            get_next_meaningful_line();        // Đọc và bỏ qua dòng "mach"
            line = get_next_meaningful_line(); // Đọc dòng chứa giá trị "10" (ví dụ)
            if (line.empty())
                throw std::runtime_error("Unexpected end of file after 'mach' keyword.");
            std::stringstream ss_m(line);
            if (!(ss_m >> out_data.num_machines) || out_data.num_machines <= 0)
            {
                throw std::runtime_error("Invalid value for number of machines at line " + std::to_string(line_num) + ". Content: '" + line + "'");
            }

            // 2. Đọc số lượng công việc
            get_next_meaningful_line();        // Đọc và bỏ qua dòng "job"
            line = get_next_meaningful_line(); // Đọc dòng chứa giá trị "35" (ví dụ)
            if (line.empty())
                throw std::runtime_error("Unexpected end of file after 'job' keyword.");
            std::stringstream ss_n(line);
            if (!(ss_n >> out_data.num_jobs) || out_data.num_jobs <= 0)
            {
                throw std::runtime_error("Invalid value for number of jobs at line " + std::to_string(line_num) + ". Content: '" + line + "'");
            }

            // 3. Đọc ctrl_factor
            get_next_meaningful_line();        // Đọc và bỏ qua dòng "ctrl_factor"
            line = get_next_meaningful_line(); // Đọc dòng chứa giá trị "0.2" (ví dụ)
            if (line.empty())
                throw std::runtime_error("Unexpected end of file after 'ctrl_factor' keyword.");
            std::stringstream ss_factor(line);
            if (!(ss_factor >> out_data.ctrl_factor) || out_data.ctrl_factor < 0.0)
            {
                throw std::runtime_error("Invalid value for control factor at line " + std::to_string(line_num) + ". Content: '" + line + "'");
            }

            // --- Hàm tiện ích để xử lý đọc vector dạng "[ v1 v2 ... vn ]" (ĐÃ SỬA ĐỂ HỖ TRỢ NHIỀU DÒNG) ---
            auto read_vector_data = [&](std::vector<int64_t> &vec, int expected_count, bool skip_first = false)
            {
                get_next_meaningful_line(); // Bỏ qua dòng mô tả (ví dụ: "proc_time")
                std::string data_buffer;    // Chuỗi để tích lũy dữ liệu số giữa các dấu ngoặc
                bool found_open_bracket = false;
                bool found_close_bracket = false;
                int start_line = line_num + 1; // Dòng bắt đầu tìm vector

                while (true)
                {
                    line = get_next_meaningful_line();
                    if (line.empty())
                    { // Đã đọc hết file mà chưa tìm thấy ngoặc đóng
                        throw std::runtime_error("Unexpected end of file while reading vector data starting near line " + std::to_string(start_line) + ". Closing bracket ']' not found.");
                    }

                    size_t current_open_bracket = line.find('[');
                    size_t current_close_bracket = line.find(']');

                    if (!found_open_bracket)
                    {
                        if (current_open_bracket != std::string::npos)
                        {
                            found_open_bracket = true;
                            // Lấy phần dữ liệu sau '[' trên dòng này
                            size_t start_pos = current_open_bracket + 1;
                            if (current_close_bracket != std::string::npos && current_close_bracket > current_open_bracket)
                            {
                                // Cả '[' và ']' trên cùng dòng
                                data_buffer += line.substr(start_pos, current_close_bracket - start_pos);
                                found_close_bracket = true;
                                break; // Hoàn thành đọc vector
                            }
                            else
                            {
                                // Chỉ có '[' trên dòng này, lấy phần còn lại
                                data_buffer += line.substr(start_pos);
                            }
                        }
                        else
                        {
                            // Dòng đầu tiên sau keyword không có '[', lỗi định dạng
                            throw std::runtime_error("Invalid vector format: Opening bracket '[' not found on the first line after keyword, near line " + std::to_string(line_num) + ". Content: '" + line + "'");
                        }
                    }
                    else
                    { // Đã tìm thấy '[' ở dòng trước
                        if (current_close_bracket != std::string::npos)
                        {
                            // Tìm thấy ']' trên dòng này
                            data_buffer += " " + line.substr(0, current_close_bracket); // Thêm phần trước ']' và dấu cách
                            found_close_bracket = true;
                            break; // Hoàn thành đọc vector
                        }
                        else
                        {
                            // Không có ']' trên dòng này, thêm toàn bộ dòng vào buffer
                            data_buffer += " " + line; // Thêm dấu cách để tách số giữa các dòng
                        }
                    }
                } // Kết thúc while đọc các dòng của vector

                if (!found_open_bracket || !found_close_bracket)
                {
                    // Trường hợp này không nên xảy ra nếu logic trên đúng, nhưng để phòng ngừa
                    throw std::runtime_error("Internal error: Failed to properly parse vector brackets starting near line " + std::to_string(start_line));
                }

                // Bây giờ xử lý data_buffer đã chứa tất cả các số
                std::stringstream ss_vec(data_buffer);
                int64_t value;
                vec.clear();
                vec.reserve(expected_count);

                if (skip_first)
                {
                    if (!(ss_vec >> value))
                    {
                        throw std::runtime_error("Error reading the element to skip in vector data collected from lines starting near " + std::to_string(start_line) + ". Buffer content: '" + data_buffer + "'");
                    }
                }

                for (int i = 0; i < expected_count; ++i)
                {
                    if (!(ss_vec >> value))
                    {
                        throw std::runtime_error("Not enough valid numbers in vector data collected from lines starting near " + std::to_string(start_line) + ". Expected " + std::to_string(expected_count) + (skip_first ? " (after skipping first)." : ".") + " Buffer content: '" + data_buffer + "'");
                    }
                    // Kiểm tra giá trị hợp lệ (có thể thêm các kiểm tra khác nếu cần)
                    if (value < 0 && skip_first)
                    { // proc_time >= 0
                        throw std::runtime_error("Invalid negative value found in proc_time vector. Value: " + std::to_string(value) + ". Buffer content: '" + data_buffer + "'");
                    }
                    if (!skip_first && value <= 0)
                    { // unit_cost > 0
                        throw std::runtime_error("Unit cost must be positive. Found " + std::to_string(value) + ". Buffer content: '" + data_buffer + "'");
                    }
                    vec.push_back(value);
                }

                // Kiểm tra xem còn phần tử thừa không
                if (ss_vec >> value)
                {
                    throw std::runtime_error("Too many numbers found in vector data collected from lines starting near " + std::to_string(start_line) + ". Expected " + std::to_string(expected_count) + (skip_first ? " (after skipping first)." : ".") + " Buffer content: '" + data_buffer + "'");
                }
            }; // Kết thúc lambda read_vector_data

            // 4. Đọc thời gian xử lý
            read_vector_data(out_data.processing_times, out_data.num_jobs, true); // Đọc num_jobs phần tử, bỏ qua cái đầu tiên

            // 5. Đọc chi phí đơn vị
            read_vector_data(out_data.unit_costs, out_data.num_machines, false); // Đọc num_machines phần tử, không bỏ qua

            // Kiểm tra ràng buộc bổ sung sau khi đọc thành công
            if (!std::is_sorted(out_data.unit_costs.begin(), out_data.unit_costs.end()))
            {
                std::cerr << "Warning: Unit costs read from file are not sorted non-decreasingly. Sorting them now." << std::endl;
                std::sort(out_data.unit_costs.begin(), out_data.unit_costs.end()); // Tự động sắp xếp
            }
        }
        catch (const std::exception &e)
        {
            std::cerr << "Error reading instance file '" << filename << "': " << e.what() << std::endl;
            return false; // Trả về false nếu có lỗi đọc
        }

        return true; // Trả về true nếu đọc thành công
    }

    int64_t CalculateEnergyUpperBound(
        int num_machines,
        int num_jobs,
        const std::vector<int64_t> &processing_times, // Original order
        const std::vector<int64_t> &unit_costs        // Sorted l_i
    )
    {
        if (num_jobs == 0 || num_machines == 0)
        {
            return 0; // No jobs or machines, no cost
        }

        // Step 1: Initialize job list S sorted by processing times (SPT)
        // We need to sort a copy to keep the original processing_times intact
        std::vector<int64_t> sorted_proc_times = processing_times;
        std::sort(sorted_proc_times.begin(), sorted_proc_times.end());

        // Step 2: Initialize machine completion times (loads)
        std::vector<int64_t> machine_loads(num_machines, 0LL);

        // Step 3-5: Assign jobs using SPT rule (List Scheduling on least loaded machine)
        for (int j = 0; j < num_jobs; ++j)
        {
            int64_t current_proc_time = sorted_proc_times[j];

            // Step 4: Find the machine with the minimum current load
            // std::min_element returns an iterator to the minimum element
            auto min_it = std::min_element(machine_loads.begin(), machine_loads.end());
            // std::distance calculates the index from the iterator
            int min_load_machine_idx = std::distance(machine_loads.begin(), min_it);

            // Step 5: Assign job j to machine theta and update its load
            machine_loads[min_load_machine_idx] += current_proc_time;
        }

        // Step 6: "Sort Ci, i ∈ M, by non-increasing order" - This step in the description
        // is likely misinterpreted or misplaced. For calculating the energy cost,
        // we need the final load (Ci) associated with its original machine cost (li).
        // We assume machine_loads[i] corresponds to unit_costs[i] (since unit_costs is sorted).
        // No actual sorting of loads is needed here before the final calculation.

        // Step 7: Calculate the upper bound energy cost (U_bar)
        int64_t energy_upper_bound = 0;
        for (int i = 0; i < num_machines; ++i)
        {
            // C_i is the final load on machine i (machine_loads[i])
            // l_i is the unit cost (unit_costs[i])
            energy_upper_bound += machine_loads[i] * unit_costs[i];
        }

        // Step 8: Return U_bar
        return energy_upper_bound;
    }

    // --- Định nghĩa hàm tính U_hat (giữ nguyên) ---
    int64_t InstanceData::CalculateEnergyLimitHat() const
    {
        const double alpha = this->ctrl_factor;

        if (alpha < 0.0 || alpha > 1.0)
        {
            std::cerr << "Warning: Control factor (alpha=" << alpha
                      << ") is outside the recommended range (0, 1). Using it as is." << std::endl;
            // Could clamp alpha here if needed: alpha = std::clamp(alpha, 0.0, 1.0);
        }

        if (processing_times.empty() || unit_costs.empty())
        {
            std::cerr << "Warning: Cannot calculate energy limit with empty jobs or machines." << std::endl;
            return 0;
        }
        // Ensure unit_costs are sorted (should be done during reading, but double-check)
        if (!std::is_sorted(this->unit_costs.begin(), this->unit_costs.end()))
        {
            std::cerr << "Error: Unit costs must be sorted before calculating energy limit." << std::endl;
            // Or sort them here: std::sort(this->unit_costs.begin(), this->unit_costs.end());
            // For now, return an error indicator
            return -1;
        }
        if (!std::all_of(this->unit_costs.begin(), this->unit_costs.end(), [](int64_t c)
                         { return c > 0; }))
        {
            std::cerr << "Error: Unit costs must be positive." << std::endl;
            return -1;
        }

        // --- Calculate U_underline (Lower Bound) ---
        const int64_t total_processing_time =
            std::accumulate(processing_times.begin(), processing_times.end(), 0LL);
        const int64_t energy_lower_bound = unit_costs[0] * total_processing_time; // l1 * Sum(pj)

        // --- Calculate U_overline (Upper Bound using C-SPT Algorithm) ---
        const int64_t energy_upper_bound = CalculateEnergyUpperBound(
            this->num_machines,
            this->num_jobs,
            this->processing_times, // Pass original processing times
            this->unit_costs        // Pass sorted unit costs
        );

        // --- Calculate U_hat using the formula: U_hat = (1 - alpha) * U_underline + alpha * U_overline ---
        // Perform calculation using double for intermediate precision
        double u_hat_double = (1.0 - alpha) * static_cast<double>(energy_lower_bound) +
                              alpha * static_cast<double>(energy_upper_bound);

        // Ensure U_hat is at least U_underline (it should be if alpha >= 0 and U_overline >= U_underline)
        if (u_hat_double < static_cast<double>(energy_lower_bound) - 1e-9)
        { // Allow small tolerance
            std::cerr << "Warning: Calculated U_hat (" << u_hat_double
                      << ") is slightly less than U_underline (" << energy_lower_bound
                      << "). Clamping U_hat to U_underline. Check alpha and bounds." << std::endl;
            u_hat_double = static_cast<double>(energy_lower_bound);
        }
        if (u_hat_double < 0)
        { // Should not happen with positive costs/times
            std::cerr << "Warning: Calculated U_hat is negative (" << u_hat_double
                      << "). Clamping to 0." << std::endl;
            u_hat_double = 0.0;
        }

        int64_t final_u_hat = static_cast<int64_t>(std::floor(u_hat_double));

        return final_u_hat;
    }

} // namespace scheduling