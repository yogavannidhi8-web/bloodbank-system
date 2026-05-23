/**
 * Hospital Blood Bank Automation System - Donors Controller
 */

document.addEventListener('DOMContentLoaded', () => {
    // Selectors
    const tableBody = document.getElementById('donors-table-tbody');
    const searchInput = document.getElementById('search-input');
    const bloodGroupFilter = document.getElementById('filter-blood-group');
    
    // Modal Selectors
    const donorModal = document.getElementById('donor-modal');
    const modalTitle = document.getElementById('modal-title');
    const donorForm = document.getElementById('donor-form');
    const addDonorBtn = document.getElementById('add-donor-btn');
    const closeModalBtn = document.getElementById('close-modal-btn');
    const cancelModalBtn = document.getElementById('cancel-modal-btn');
    const eligibilityContainer = document.getElementById('eligibility-container');
    
    // Form field selectors
    const donorIdInput = document.getElementById('edit-donor-id');
    const nameInput = document.getElementById('donor-name');
    const dobInput = document.getElementById('donor-dob');
    const genderSelect = document.getElementById('donor-gender');
    const bgSelect = document.getElementById('donor-bg');
    const eligSelect = document.getElementById('donor-eligibility');
    const phoneInput = document.getElementById('donor-phone');
    const emailInput = document.getElementById('donor-email');
    const addressInput = document.getElementById('donor-address');
    const notesInput = document.getElementById('donor-notes');

    let allDonors = []; // Cache list of donors

    /**
     * Loads the entire database donor profiles log.
     */
    async function fetchDonors() {
        try {
            const response = await apiRequest('/api/donors');
            if (!response || !response.ok) return;

            allDonors = await response.json();
            renderDonors(allDonors);
        } catch (err) {
            console.error('Error fetching donors:', err);
        }
    }

    /**
     * Renders filtered donor list on the retro grid table.
     */
    function renderDonors(donorsList) {
        tableBody.innerHTML = '';

        if (donorsList.length === 0) {
            tableBody.innerHTML = '<tr><td colspan="9" style="text-align: center; color: var(--cream-dim);">No donors found in the logs.</td></tr>';
            return;
        }

        donorsList.forEach(donor => {
            const tr = document.createElement('tr');
            
            // Status badge styling
            let badgeClass = donor.is_eligible ? 'badge-available' : 'badge-expired';
            let badgeText = donor.is_eligible ? 'ELIGIBLE' : 'HOLD';
            if (donor.donation_status === 'Blood Donated') {
                badgeClass = 'badge-available';
                badgeText = 'DONATED';
            }

            tr.innerHTML = `
                <td>${donor.donor_id}</td>
                <td class="text-glow">${donor.full_name}</td>
                <td class="text-gold" style="font-weight:bold;">${donor.blood_group}</td>
                <td>${donor.date_of_birth}</td>
                <td>${donor.gender}</td>
                <td>
                    <div>${donor.phone || 'N/A'}</div>
                    <div style="font-size:0.8rem; color:var(--cream-dim);">${donor.email || ''}</div>
                </td>
                <td>${donor.last_donation_date || '<em style="color:var(--cream-dim);">Never</em>'}</td>
                <td><span class="badge ${badgeClass}">${badgeText}</span></td>
                <td>
                    <button class="btn btn-secondary edit-btn" data-id="${donor.donor_id}" style="font-size: 0.9rem; padding: 4px 10px;">
                        Edit
                    </button>
                    <button class="btn btn-danger delete-btn" data-id="${donor.donor_id}" style="font-size: 0.9rem; padding: 4px 10px;">
                        Delete
                    </button>
                </td>
            `;

            // Bind click handlers to actions
            tr.querySelector('.edit-btn').addEventListener('click', () => openEditModal(donor));
            tr.querySelector('.delete-btn').addEventListener('click', () => deleteDonor(donor.donor_id));

            tableBody.appendChild(tr);
        });
    }

    /**
     * Local client filters without server spamming.
     */
    function applyFilters() {
        const query = searchInput.value.toLowerCase().trim();
        const bgVal = bloodGroupFilter.value;

        const filtered = allDonors.filter(donor => {
            const matchesQuery = donor.full_name.toLowerCase().includes(query);
            const matchesBg = bgVal === "" || donor.blood_group === bgVal;
            return matchesQuery && matchesBg;
        });

        renderDonors(filtered);
    }

    searchInput.addEventListener('input', applyFilters);
    bloodGroupFilter.addEventListener('change', applyFilters);

    /**
     * Modal Lifecycle controls
     */
    function openCreateModal() {
        donorForm.reset();
        donorIdInput.value = '';
        modalTitle.innerText = 'Register Donor Profile';
        eligibilityContainer.style.display = 'none'; // Only editing profiles changes eligibility
        donorModal.classList.add('show');
    }

    function openEditModal(donor) {
        modalTitle.innerText = `Edit Donor [ID: ${donor.donor_id}]`;
        donorIdInput.value = donor.donor_id;
        nameInput.value = donor.full_name;
        dobInput.value = donor.date_of_birth;
        genderSelect.value = donor.gender;
        bgSelect.value = donor.blood_group;
        eligSelect.value = donor.is_eligible ? "1" : "0";
        phoneInput.value = donor.phone || '';
        emailInput.value = donor.email || '';
        addressInput.value = donor.address || '';
        notesInput.value = donor.medical_notes || '';
        
        eligibilityContainer.style.display = 'block'; // Show status select
        donorModal.classList.add('show');
    }

    function closeModal() {
        donorModal.classList.remove('show');
    }

    addDonorBtn.addEventListener('click', openCreateModal);
    closeModalBtn.addEventListener('click', closeModal);
    cancelModalBtn.addEventListener('click', closeModal);

    // Save/Submit Form
    donorForm.addEventListener('submit', async (e) => {
        e.preventDefault();

        const id = donorIdInput.value;
        const isEdit = id !== '';

        const payload = {
            full_name: nameInput.value.trim(),
            date_of_birth: dobInput.value,
            gender: genderSelect.value,
            blood_group: bgSelect.value,
            phone: phoneInput.value.trim() || null,
            email: emailInput.value.trim() || null,
            address: addressInput.value.trim() || null,
            medical_notes: notesInput.value.trim() || null
        };

        if (isEdit) {
            payload.is_eligible = eligSelect.value === "1";
        }

        const endpoint = isEdit ? `/api/donors/${id}` : '/api/donors';
        const method = isEdit ? 'PUT' : 'POST';

        try {
            const response = await apiRequest(endpoint, {
                method,
                body: JSON.stringify(payload)
            });

            if (response && response.ok) {
                closeModal();
                fetchDonors(); // refresh
            } else {
                const err = await response.json();
                alert(`Error: ${err.error || 'Failed to save donor profile.'}`);
            }
        } catch (err) {
            console.error('Save failed:', err);
        }
    });

    /**
     * Triggers record deletion after user approval confirmation.
     */
    async function deleteDonor(donorId) {
        if (!confirm(`Are you absolutely sure you want to delete Donor Profile ID ${donorId}? This action cannot be undone.`)) {
            return;
        }

        try {
            const response = await apiRequest(`/api/donors/${donorId}`, {
                method: 'DELETE'
            });

            if (response && response.ok) {
                fetchDonors();
            } else {
                const err = await response.json();
                alert(`Error: ${err.error || 'Failed to delete donor profile.'}`);
            }
        } catch (err) {
            console.error('Delete failed:', err);
        }
    }

    // Initial triggers
    fetchDonors();
});
